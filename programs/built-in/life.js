// Conway's Game of Life, in JavaScript, as a picture of dots: any key ends it. Type "life"
import { canvas, dot, paint, key, theme } from "silden";

const w = 160, h = 90;
const colors = [theme("background"), theme("text"), theme("accent")];
let now = new Uint8Array(w * h).map(() => (Math.random() < 0.3 ? 1 : 0));
let next = new Uint8Array(w * h);
let rounds = 0;

canvas(w, h);
now.forEach((v, i) => dot(i % w, Math.floor(i / w), colors[v]));
while (key(1) === "") {
  paint();
  for (let y = 0; y < h; y++) {
    const up = ((y + h - 1) % h) * w, at = y * w, down = ((y + 1) % h) * w;
    for (let x = 0; x < w; x++) {
      const l = (x + w - 1) % w, r = (x + 1) % w;
      const n = (now[up + l] & 1) + (now[up + x] & 1) + (now[up + r] & 1) + (now[at + l] & 1) + (now[at + r] & 1) + (now[down + l] & 1) + (now[down + x] & 1) + (now[down + r] & 1);
      const was = now[at + x], v = n === 3 ? (was ? 1 : 3) : n === 2 && was ? 1 : 0; // 3: just born
      next[at + x] = v;
      if (v !== was) dot(x, y, colors[v === 3 ? 2 : v]);
    }
  }
  [now, next] = [next, now];
  rounds++;
}
console.log(`${rounds} rounds, ${now.filter((v) => v).length} alive`);
