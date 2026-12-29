// SPDX-License-Identifier: MIT -- BRAINIAC FX website: one demo at a time
const audio = new Audio(); let on = null;
const stop = () => { audio.pause(); on?.setAttribute("aria-pressed", "false"); on = null; };
audio.addEventListener("ended", stop);
for (const b of document.querySelectorAll(".play")) b.addEventListener("click", () => {
  const same = on === b; stop(); if (same) return;
  on = b; b.setAttribute("aria-pressed", "true"); audio.src = b.dataset.src; audio.play().catch(stop);
});
