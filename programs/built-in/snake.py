# Snake, in Python: the arrows steer, Escape ends it. Type "snake"
import silden
import random

w, h = silden.size()
w = min(w // 2, 40)
h = min(h - 4, 24)
left = (silden.size()[0] - w * 2) // 2


def cell(x, y, color):
    silden.fill(left + x * 2, 2 + y, 2, 1, " ", behind=color)


def food():
    while True:
        p = (random.randrange(w), random.randrange(h))
        if p not in snake:
            return p


snake = [(w // 2 - i, h // 2) for i in range(4)]
way = (1, 0)
ways = {"up": (0, -1), "down": (0, 1), "left": (-1, 0), "right": (1, 0)}
apple = food()

silden.clear()
silden.box(left - 1, 1, w * 2 + 2, h + 2, "SNAKE", "accent")
for p in snake:
    cell(*p, "good")
cell(*apple, "bad")

while True:
    silden.text(left, h + 3, f"{len(snake) - 4} eaten ", "bright")
    silden.show()
    end = silden.ticks() + max(50, 140 - 2 * len(snake))
    turn = way
    while (left_ms := end - silden.ticks()) > 0:
        k = silden.key(left_ms)
        if k == "escape":
            turn = None
            break
        d = ways.get(k)
        if d and d[0] != -way[0]:
            turn = d
    if turn is None:
        break
    way = turn
    head = (snake[0][0] + way[0], snake[0][1] + way[1])
    if head in snake[:-1] or not (0 <= head[0] < w and 0 <= head[1] < h):
        silden.beep(220, 300)
        break
    snake.insert(0, head)
    cell(*head, "good")
    if head == apple:
        silden.beep(880, 60)
        apple = food()
        cell(*apple, "bad")
    else:
        cell(*snake.pop(), "background")

print(f"{len(snake) - 4} eaten")
