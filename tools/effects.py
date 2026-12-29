# SPDX-License-Identifier: MIT
"""The effects as the website and the manual tell them: name, short name, the BRAINIAC engine its demo is played on, the
demo's seed, what it does, T: follows the clock, V: follows V/OCT. Then the demos of whole chains.
  effects.py          renders the demos: BRAINIAC's own, from its website's folder, through firmware/fx/demo.cpp
                      (BRAINIAC=/path/to/its/docs/assets/demo; needs ffmpeg and a C++ compiler)"""
EFFECTS = [
 ('CUT', 'CUT', 'DRUM', 1, 'Cuts what you play into phrases as you play it, then repeats and rolls the pieces.', 'T'),
 ('SHUFFLE', 'SHUF', 'DRUM', 7, 'Slices a bar and puts it back in another order: reversed, slowed, repeated.', 'T'),
 ('STUTTER', 'STUT', 'BAYAREA', 3, 'Catches a small piece and repeats it.', 'T'),
 ('SCRUB', 'SCRB', 'FM', 2, 'Runs about in the last moments of the sound, like a hand on a tape.', 'T'),
 ('SPLICE', 'SPLC', 'RUSSOLO', 5, 'Catches a loop, takes it apart and plays the pieces: reordered, stuck, turned round, octaves away.', 'TV'),
 ('DIST', 'DIST', 'OBRADOR', 1, 'Distortion: saturated, folded, lopsided, smeared, or in two bands driven apart.', 'V'),
 ('BENT', 'BENT', 'DRUM', 4, 'A circuit-bent filter that collapses and starts again.', 'T'),
 ('CRUSH', 'CRSH', 'SYNCLAVIER', 4, 'Fewer bits, a lower sample rate, and an unsteady clock.', ''),
 ('TEAR', 'TEAR', 'HIVE', 2, 'Layers of very short delay that tear when the sound is loud.', ''),
 ('GRIND', 'GRND', 'DRUID', 6, 'A crude pitch shifter whose joins buzz.', 'V'),
 ('FLIP', 'FLIP', 'CALIGULA', 1, 'Turns single samples upside down and folds the sound inside out.', 'T'),
 ('MONSTER', 'MNST', 'ANIMA', 6, 'A ring modulator that follows the pitch of what you play.', 'V'),
 ('ECHO', 'ECHO', 'BAYAREA', 5, 'A delay with two heads, each at its own speed, feeding back into itself.', 'V')]
CHAINS = [
 ('Drums', 'DRUM', 4, 'SPLICE, CUT, DIST, FLIP. Then new connections, and some reverb.'),
 ('Strings', 'DRUID', 5, 'CRUSH, GRIND, STUTTER, DIST. Then new connections, and some reverb.'),
 ('Noise', 'FURNACE', 2, 'CRUSH, CUT, GRIND, FLIP. Then new connections, and some reverb.')]
if __name__ == '__main__':
    import os, subprocess, tempfile
    from concurrent.futures import ThreadPoolExecutor
    ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'); FROM = os.environ['BRAINIAC']; TO = ROOT + '/docs/assets/demo'; os.makedirs(TO, exist_ok=True)
    with tempfile.TemporaryDirectory() as d:
        subprocess.check_call(['c++', '-std=c++20', '-O2', '-w', ROOT + '/firmware/fx/demo.cpp', '-o', d + '/demo'])
        def one(job):
            name, what, src, seed = job
            raw = subprocess.check_output(['ffmpeg', '-v', 'error', '-i', '%s/%s.mp3' % (FROM, src.lower()), '-ac', '1', '-ar', '44100', '-f', 's16le', '-'])
            p = subprocess.run([d + '/demo', what, str(seed)], input=raw, capture_output=True, check=True)
            subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 's16le', '-ar', '44100', '-ac', '2', '-i', '-', '-map_metadata', '-1', '-b:a', '160k', '%s/%s.mp3' % (TO, name)], input=p.stdout, check=True)
            return name + p.stderr.decode().rstrip()
        jobs = [(n.lower(), n, s, k) for n, _, s, k, _, _ in EFFECTS] + [('chain%d' % (i + 1), 'chain', s, k) for i, (_, s, k, _) in enumerate(CHAINS)]
        with ThreadPoolExecutor(6) as pool: print('\n'.join(pool.map(one, jobs)))
