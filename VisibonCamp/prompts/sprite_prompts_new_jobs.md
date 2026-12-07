# 새 직업 6종 스프라이트 프롬프트

대상: 음유시인(bard) · 도적(rogue) · 기사(knight) · 연금술사(alchemist) · 수도승(monk) · 드루이드(druid)

## 공통 규칙
- 순서: **① 기준(서 있는 1장) → ② 걷기 → ③ idle → ④ rest**. 같은 대화창에서 이어서 요청한다.
- ①에는 **완성된 전사 이미지**를, ②~④에는 **그 직업의 ① 결과**를 첨부한다.
- 모든 시트는 오른쪽을 보는 4프레임, 128×32 가로 스트립.
- 파일 이름은 jobs.json 경로와 맞춘다: `sprites/<id>.png`(걷기), `sprites/<id>_idle.png`, `sprites/<id>_rest.png`

| 직업 | 대표색 (jobs.json tint) | 실루엣 포인트 | idle 동작 | rest 동작 |
|---|---|---|---|---|
| 음유시인 | 연두 (200,255,170) | 깃털 모자 + 류트 | 모자 깃털 흔들림 | 통나무에 앉아 류트 연주 |
| 도적 | 회청색 (150,150,175) | 입 가리개 스카프 + 단검 | 좌우 두리번 | 상자에 앉아 동전 튕기기 |
| 기사 | 은청색 (200,215,235) | 투구 면갑 + 큰 방패 | 휘장 자락 흔들림 | 칼을 무릎에 얹고 닦기 |
| 연금술사 | 보라 (225,165,255) | 이마의 고글 + 플라스크 | 플라스크 기포 | 앉아서 플라스크 흔들기 |
| 수도승 | 주황 (255,195,120) | 민머리 + 염주 + 붕대 감은 손 | 허리띠 자락 흔들림 | 가부좌로 떠서 명상 |
| 드루이드 | 청록 (120,200,160) | 나뭇가지 관 + 새싹 지팡이 | 지팡이 잎 흔들림 | 앉아서 작은 새와 놀기 |

> 초록 계열이 셋(레인저·음유시인·드루이드)이다. 색만으로는 비슷해 보일 수 있으니 실루엣 포인트(후드+활 / 깃털 모자+류트 / 나뭇가지 관+지팡이)를 꼭 살린다.

---

## ② 걷기 시트 (6종 공통, 각 직업의 ① 결과를 첨부)

```
Using the attached character exactly as the design reference
(same colors, same proportions, same outline, same size),
create a horizontal sprite sheet of 4 frames, each frame a 32x32 cell,
total 128x32 pixels, arranged left to right with no gaps or padding.
Walk cycle facing RIGHT: frame 1 contact (right foot forward),
frame 2 passing (body 1 pixel higher), frame 3 contact (left foot forward),
frame 4 passing (body 1 pixel higher).
Head, hat and held item must be identical in every frame;
only legs, arms and a 1-pixel bob change.
Pixel art, crisp square pixels, max 14 colors, no anti-aliasing,
no dithering, no text, no border.
The background must be alpha 0 (fully transparent PNG). Every pixel outside the character
must have alpha 0, and every pixel of the character must have alpha 255 (no semi-transparent pixels).
Do NOT draw a checkerboard pattern or any background color to represent transparency.
```

---

## 음유시인 (bard)

### ① 기준
```
Pixel art game sprite, 32x32 pixel character drawn on a visible 32x32 grid,
upscaled with nearest-neighbor so each pixel is a crisp square block.
Chibi proportions: 2 to 2.5 heads tall, big round head, small body, short stubby limbs.
Side view facing RIGHT, full body, standing idle pose, character centered,
feet touching the bottom edge of the 32x32 area.
1-pixel dark outline around the whole silhouette (single outline color, not pure black).
Limited palette: max 14 colors total. Each material uses a 3-step ramp
(base, shadow, highlight). Light comes from the top-left.
Flat shading, no gradients, no anti-aliasing, no dithering, no blur, no glow.
The background must be alpha 0 (fully transparent PNG). Every pixel outside the character
must have alpha 0, and every pixel of the character must have alpha 255 (no semi-transparent pixels).
Do NOT draw a checkerboard pattern or any background color to represent transparency.
No ground shadow, no text, no border.
Use the attached warrior sprite as the style reference: same head size,
same body proportions, same outline color, same shading style.

Character: fantasy BARD.
Floppy light-green cap with one long red feather sticking backward,
light yellow-green tunic with puffy sleeves, brown belt and brown boots,
a small wooden lute held across the body with the front hand on the strings.
Main color: light yellow-green. Accent: red feather and warm brown wood.
```

### ③ idle
```
Using the attached character exactly as the design reference
(same colors, same proportions, same outline, same size),
create a horizontal sprite sheet of 4 frames, each frame a 32x32 cell,
total 128x32 pixels, arranged left to right with no gaps or padding.

Idle breathing loop, facing RIGHT, standing still, feet never move:
frame 1: neutral pose.
frame 2: torso and head 1 pixel lower (breathing out), the red feather on the cap tilts 1 pixel backward.
frame 3: same as frame 2, eyes closed (blink, 1-pixel line).
frame 4: back to neutral, the feather returns to its original position.
The lute stays in the same position in every frame.
Only the torso/head bob, the feather and the eyes change. Feet stay fixed on the bottom row.

Pixel art, crisp square pixels, max 14 colors, flat shading,
no anti-aliasing, no dithering, no blur, no glow, no text, no border.
The background must be alpha 0 (fully transparent PNG). Every pixel outside the character
must have alpha 0, and every pixel of the character must have alpha 255 (no semi-transparent pixels).
Do NOT draw a checkerboard pattern or any background color to represent transparency.
```

### ④ rest: 통나무에 앉아 류트 연주
```
Using the attached character exactly as the design reference
(same colors, same proportions, same outline, same head size),
create a horizontal sprite sheet of 4 frames, each frame a 32x32 cell,
total 128x32 pixels, arranged left to right with no gaps or padding.

Resting loop, side view facing RIGHT: the bard sits on a short wooden log,
playing the lute held on the lap. The log is seen from the side, about 14 pixels wide
and 5 pixels tall, brown with a darker bark outline, resting on the bottom row of the cell.
The log, legs, body and lute never move in any frame. Eyes are happily closed.
frame 1: strumming hand above the strings, head upright.
frame 2: strumming hand 2 pixels lower (strum down), head tilts 1 pixel forward.
frame 3: strumming hand back up, head upright, the feather tilts 1 pixel backward.
frame 4: strumming hand 2 pixels lower again, head tilts 1 pixel backward.
Only the strumming hand, the head tilt and the feather change.

Pixel art, crisp square pixels, max 16 colors including the log, flat shading,
no anti-aliasing, no dithering, no blur, no glow, no text, no music note symbols, no border.
Everything (character and log) must fit inside each 32x32 cell.
The background must be alpha 0 (fully transparent PNG). Every pixel outside the character
and the log must have alpha 0, and every drawn pixel must have alpha 255 (no semi-transparent pixels).
Do NOT draw a checkerboard pattern or any background color to represent transparency.
```

---

## 도적 (rogue)

### ① 기준
```
Pixel art game sprite, 32x32 pixel character drawn on a visible 32x32 grid,
upscaled with nearest-neighbor so each pixel is a crisp square block.
Chibi proportions: 2 to 2.5 heads tall, big round head, small body, short stubby limbs.
Side view facing RIGHT, full body, standing idle pose, character centered,
feet touching the bottom edge of the 32x32 area.
1-pixel dark outline around the whole silhouette (single outline color, not pure black).
Limited palette: max 14 colors total. Each material uses a 3-step ramp
(base, shadow, highlight). Light comes from the top-left.
Flat shading, no gradients, no anti-aliasing, no dithering, no blur, no glow.
The background must be alpha 0 (fully transparent PNG). Every pixel outside the character
must have alpha 0, and every pixel of the character must have alpha 255 (no semi-transparent pixels).
Do NOT draw a checkerboard pattern or any background color to represent transparency.
No ground shadow, no text, no border.
Use the attached warrior sprite as the style reference: same head size,
same body proportions, same outline color, same shading style.

Character: fantasy ROGUE.
Dark slate-gray scarf wrapped over the mouth and nose so only the eyes show,
with one scarf tail hanging behind the neck,
short dark slate-blue cloak, gray leather vest, dark boots,
a short dagger held low in the front hand, a small coin pouch on the belt.
No hood (the head shape stays visible, to look different from the ranger).
Main color: muted slate gray-blue. Accent: a small gold coin pouch buckle.
```

### ③ idle
```
Using the attached character exactly as the design reference
(same colors, same proportions, same outline, same size),
create a horizontal sprite sheet of 4 frames, each frame a 32x32 cell,
total 128x32 pixels, arranged left to right with no gaps or padding.

Idle breathing loop, facing RIGHT, standing still, feet never move:
frame 1: neutral pose, eyes looking forward.
frame 2: torso and head 1 pixel lower (breathing out), the scarf tail sways 1 pixel backward,
         eyes look back over the shoulder (pupils shift 1 pixel to the left).
frame 3: same as frame 2, eyes look forward again.
frame 4: back to neutral, the scarf tail returns, eyes closed (blink, 1-pixel line).
The dagger stays in the same position in every frame.
Only the torso/head bob, the scarf tail and the eyes change. Feet stay fixed on the bottom row.

Pixel art, crisp square pixels, max 14 colors, flat shading,
no anti-aliasing, no dithering, no blur, no glow, no text, no border.
The background must be alpha 0 (fully transparent PNG). Every pixel outside the character
must have alpha 0, and every pixel of the character must have alpha 255 (no semi-transparent pixels).
Do NOT draw a checkerboard pattern or any background color to represent transparency.
```

### ④ rest: 상자에 앉아 동전 튕기기
```
Using the attached character exactly as the design reference
(same colors, same proportions, same outline, same head size),
create a horizontal sprite sheet of 4 frames, each frame a 32x32 cell,
total 128x32 pixels, arranged left to right with no gaps or padding.

Resting loop, side view facing RIGHT: the rogue sits on a small wooden crate,
one leg crossed over the other, lazily flipping a gold coin with the front hand.
The crate is about 10 pixels wide and 7 pixels tall, brown planks with a darker outline,
resting on the bottom row of the cell. The dagger lies on top of the crate beside the rogue.
The crate, dagger, legs and body never move in any frame.
frame 1: coin resting on the thumb of the raised front hand, eyes on the coin.
frame 2: coin 3 pixels above the hand (2x2 gold pixels), eyes look up 1 pixel.
frame 3: coin 5 pixels above the hand, shown edge-on (1x2 gold pixels), eyes look up.
frame 4: coin back near the hand at 1 pixel above it, eyes follow it down.
Only the coin, the eyes and a tiny 1-pixel thumb flick change.

Pixel art, crisp square pixels, max 16 colors including the crate, flat shading,
no anti-aliasing, no dithering, no blur, no glow, no text, no border.
Everything (character and props) must fit inside each 32x32 cell.
The background must be alpha 0 (fully transparent PNG). Every pixel outside the character
and the props must have alpha 0, and every drawn pixel must have alpha 255 (no semi-transparent pixels).
Do NOT draw a checkerboard pattern or any background color to represent transparency.
```

---

## 기사 (knight)

### ① 기준
```
Pixel art game sprite, 32x32 pixel character drawn on a visible 32x32 grid,
upscaled with nearest-neighbor so each pixel is a crisp square block.
Chibi proportions: 2 to 2.5 heads tall, big round head, small body, short stubby limbs.
Side view facing RIGHT, full body, standing idle pose, character centered,
feet touching the bottom edge of the 32x32 area.
1-pixel dark outline around the whole silhouette (single outline color, not pure black).
Limited palette: max 14 colors total. Each material uses a 3-step ramp
(base, shadow, highlight). Light comes from the top-left.
Flat shading, no gradients, no anti-aliasing, no dithering, no blur, no glow.
The background must be alpha 0 (fully transparent PNG). Every pixel outside the character
must have alpha 0, and every pixel of the character must have alpha 255 (no semi-transparent pixels).
Do NOT draw a checkerboard pattern or any background color to represent transparency.
No ground shadow, no text, no border.
Use the attached warrior sprite as the style reference: same head size,
same body proportions, same outline color, same shading style.

Character: fantasy KNIGHT in heavy armor.
Round full helmet covering the whole head with a horizontal eye slit (eyes visible as 2 dark pixels),
silver plate armor, a blue tabard with a small white cross over the chest,
a large kite shield held in front of the body, a sword on the hip.
Looks heavier and bulkier than the warrior (who wears light red armor and a plume).
No plume on the helmet.
Main color: steel silver with a light blue tint. Accent: royal blue tabard.
```

### ③ idle
```
Using the attached character exactly as the design reference
(same colors, same proportions, same outline, same size),
create a horizontal sprite sheet of 4 frames, each frame a 32x32 cell,
total 128x32 pixels, arranged left to right with no gaps or padding.

Idle breathing loop, facing RIGHT, standing still, feet never move:
frame 1: neutral pose.
frame 2: torso and head 1 pixel lower (breathing out), the hem of the blue tabard sways 1 pixel backward.
frame 3: same as frame 2, the eye slit shows one bright highlight pixel on the helmet edge.
frame 4: back to neutral, the tabard returns to its original position.
The shield and sword stay in the same position in every frame.
Only the torso/head bob, the tabard hem and the helmet highlight change. Feet stay fixed on the bottom row.

Pixel art, crisp square pixels, max 14 colors, flat shading,
no anti-aliasing, no dithering, no blur, no glow, no text, no border.
The background must be alpha 0 (fully transparent PNG). Every pixel outside the character
must have alpha 0, and every pixel of the character must have alpha 255 (no semi-transparent pixels).
Do NOT draw a checkerboard pattern or any background color to represent transparency.
```

### ④ rest: 앉아서 칼 닦기
```
Using the attached character exactly as the design reference
(same colors, same proportions, same outline, same head size),
create a horizontal sprite sheet of 4 frames, each frame a 32x32 cell,
total 128x32 pixels, arranged left to right with no gaps or padding.

Resting loop, side view facing RIGHT: the knight sits on a short wooden log
with the sword laid across the knees, polishing the blade with a small white cloth.
The log is seen from the side, about 14 pixels wide and 5 pixels tall,
brown with a darker bark outline, resting on the bottom row of the cell.
The kite shield leans against the front of the log. The helmet stays on.
The log, shield, sword, legs, body and head never move in any frame.
frame 1: cloth hand at the base of the blade.
frame 2: cloth hand 2 pixels along the blade toward the tip.
frame 3: cloth hand 4 pixels along the blade, one white shine pixel appears on the blade behind the cloth.
frame 4: cloth hand back at the base, the shine pixel is gone.
Only the cloth hand and the shine pixel change.

Pixel art, crisp square pixels, max 16 colors including the log, flat shading,
no anti-aliasing, no dithering, no blur, no glow, no text, no border.
Everything (character and props) must fit inside each 32x32 cell.
The background must be alpha 0 (fully transparent PNG). Every pixel outside the character
and the props must have alpha 0, and every drawn pixel must have alpha 255 (no semi-transparent pixels).
Do NOT draw a checkerboard pattern or any background color to represent transparency.
```

---

## 연금술사 (alchemist)

### ① 기준
```
Pixel art game sprite, 32x32 pixel character drawn on a visible 32x32 grid,
upscaled with nearest-neighbor so each pixel is a crisp square block.
Chibi proportions: 2 to 2.5 heads tall, big round head, small body, short stubby limbs.
Side view facing RIGHT, full body, standing idle pose, character centered,
feet touching the bottom edge of the 32x32 area.
1-pixel dark outline around the whole silhouette (single outline color, not pure black).
Limited palette: max 14 colors total. Each material uses a 3-step ramp
(base, shadow, highlight). Light comes from the top-left.
Flat shading, no gradients, no anti-aliasing, no dithering, no blur, no glow.
The background must be alpha 0 (fully transparent PNG). Every pixel outside the character
must have alpha 0, and every pixel of the character must have alpha 255 (no semi-transparent pixels).
Do NOT draw a checkerboard pattern or any background color to represent transparency.
No ground shadow, no text, no border.
Use the attached warrior sprite as the style reference: same head size,
same body proportions, same outline color, same shading style.

Character: fantasy ALCHEMIST.
Round brass goggles pushed up on the forehead,
knee-length lavender-purple coat with rolled-up sleeves, brown leather apron and boots,
a belt with 2-3 tiny potion bottles (red, green),
a round glass flask with bright green liquid held up in the front hand.
The flask liquid is solid pixels, no glow effect.
Main color: lavender purple. Accent: brass goggles and green potion.
```

### ③ idle
```
Using the attached character exactly as the design reference
(same colors, same proportions, same outline, same size),
create a horizontal sprite sheet of 4 frames, each frame a 32x32 cell,
total 128x32 pixels, arranged left to right with no gaps or padding.

Idle breathing loop, facing RIGHT, standing still, feet never move:
frame 1: neutral pose, one 1-pixel bubble at the bottom of the green liquid in the flask.
frame 2: torso and head 1 pixel lower (breathing out), the bubble rises 1 pixel.
frame 3: same as frame 2, eyes closed (blink, 1-pixel line), the bubble rises to the liquid surface.
frame 4: back to neutral, the bubble pops into one light-green pixel just above the flask mouth.
The flask and hand stay in the same position in every frame.
Only the torso/head bob, the bubble and the eyes change. Feet stay fixed on the bottom row.
All bubble pixels are solid colors, no glow effect.

Pixel art, crisp square pixels, max 14 colors, flat shading,
no anti-aliasing, no dithering, no blur, no glow, no text, no border.
The background must be alpha 0 (fully transparent PNG). Every pixel outside the character
must have alpha 0, and every pixel of the character must have alpha 255 (no semi-transparent pixels).
Do NOT draw a checkerboard pattern or any background color to represent transparency.
```

### ④ rest: 앉아서 플라스크 흔들기
```
Using the attached character exactly as the design reference
(same colors, same proportions, same outline, same head size),
create a horizontal sprite sheet of 4 frames, each frame a 32x32 cell,
total 128x32 pixels, arranged left to right with no gaps or padding.

Resting loop, side view facing RIGHT: the alchemist sits on the ground with legs stretched forward,
goggles pulled down over the eyes, gently swirling a round flask of green liquid held up in the front hand.
A small open wooden box with 2 tiny potion bottles sits on the ground in front.
The robe and legs rest on the bottom row of the cell.
The box, legs, body and head never move in any frame.
frame 1: flask tilted 1 pixel to the left, liquid surface slanted.
frame 2: flask upright, one 1-pixel bubble inside.
frame 3: flask tilted 1 pixel to the right, liquid surface slanted the other way, the bubble rises.
frame 4: flask upright, the bubble pops into one light-green pixel above the flask mouth.
Only the flask hand, the liquid and the bubble change. All pixels solid, no glow effect.

Pixel art, crisp square pixels, max 16 colors including the box, flat shading,
no anti-aliasing, no dithering, no blur, no glow, no smoke, no text, no border.
Everything (character and props) must fit inside each 32x32 cell.
The background must be alpha 0 (fully transparent PNG). Every pixel outside the character
and the props must have alpha 0, and every drawn pixel must have alpha 255 (no semi-transparent pixels).
Do NOT draw a checkerboard pattern or any background color to represent transparency.
```

---

## 수도승 (monk)

### ① 기준
```
Pixel art game sprite, 32x32 pixel character drawn on a visible 32x32 grid,
upscaled with nearest-neighbor so each pixel is a crisp square block.
Chibi proportions: 2 to 2.5 heads tall, big round head, small body, short stubby limbs.
Side view facing RIGHT, full body, standing idle pose, character centered,
feet touching the bottom edge of the 32x32 area.
1-pixel dark outline around the whole silhouette (single outline color, not pure black).
Limited palette: max 14 colors total. Each material uses a 3-step ramp
(base, shadow, highlight). Light comes from the top-left.
Flat shading, no gradients, no anti-aliasing, no dithering, no blur, no glow.
The background must be alpha 0 (fully transparent PNG). Every pixel outside the character
must have alpha 0, and every pixel of the character must have alpha 255 (no semi-transparent pixels).
Do NOT draw a checkerboard pattern or any background color to represent transparency.
No ground shadow, no text, no border.
Use the attached warrior sprite as the style reference: same head size,
same body proportions, same outline color, same shading style.

Character: fantasy MONK, unarmed martial artist.
Bare round head with no hat and no hair,
warm orange wrap-around robe tied with a long brown sash whose end hangs behind,
a string of large brown prayer beads around the neck,
hands wrapped in white cloth bandages, held up as loose fists in a calm ready stance,
simple sandals. No weapon.
Main color: warm orange. Accent: brown sash and beads.
```

### ③ idle
```
Using the attached character exactly as the design reference
(same colors, same proportions, same outline, same size),
create a horizontal sprite sheet of 4 frames, each frame a 32x32 cell,
total 128x32 pixels, arranged left to right with no gaps or padding.

Idle breathing loop, facing RIGHT, standing still in a calm ready stance, feet never move:
frame 1: neutral pose.
frame 2: torso and head 1 pixel lower (slow breath out), the sash end sways 1 pixel backward.
frame 3: same as frame 2, eyes closed (blink, 1-pixel line).
frame 4: back to neutral, the sash end returns to its original position.
The fists stay in the same position relative to the body in every frame.
Only the torso/head bob, the sash end and the eyes change. Feet stay fixed on the bottom row.

Pixel art, crisp square pixels, max 14 colors, flat shading,
no anti-aliasing, no dithering, no blur, no glow, no text, no border.
The background must be alpha 0 (fully transparent PNG). Every pixel outside the character
must have alpha 0, and every pixel of the character must have alpha 255 (no semi-transparent pixels).
Do NOT draw a checkerboard pattern or any background color to represent transparency.
```

### ④ rest: 가부좌로 떠서 명상
```
Using the attached character exactly as the design reference
(same colors, same proportions, same outline, same head size),
create a horizontal sprite sheet of 4 frames, each frame a 32x32 cell,
total 128x32 pixels, arranged left to right with no gaps or padding.

Resting loop, side view facing RIGHT: the monk meditates cross-legged, floating slightly above the ground,
eyes closed, hands resting on the knees. No props.
The whole body shape never changes, only its height moves.
frame 1: lowest point, the bottom of the crossed legs 2 pixels above the bottom row of the cell.
frame 2: the whole body 1 pixel higher, the sash end sways 1 pixel down.
frame 3: the whole body 2 pixels higher (highest point).
frame 4: the whole body 1 pixel higher than frame 1, the sash end returns.
Keep the body identical in every frame, just moved vertically.

Pixel art, crisp square pixels, max 14 colors, flat shading,
no anti-aliasing, no dithering, no blur, no glow, no aura, no text, no border.
Everything must fit inside each 32x32 cell.
The background must be alpha 0 (fully transparent PNG). Every pixel outside the character
must have alpha 0, and every drawn pixel must have alpha 255 (no semi-transparent pixels).
Do NOT draw a checkerboard pattern or any background color to represent transparency.
```

---

## 드루이드 (druid)

### ① 기준
```
Pixel art game sprite, 32x32 pixel character drawn on a visible 32x32 grid,
upscaled with nearest-neighbor so each pixel is a crisp square block.
Chibi proportions: 2 to 2.5 heads tall, big round head, small body, short stubby limbs.
Side view facing RIGHT, full body, standing idle pose, character centered,
feet touching the bottom edge of the 32x32 area.
1-pixel dark outline around the whole silhouette (single outline color, not pure black).
Limited palette: max 14 colors total. Each material uses a 3-step ramp
(base, shadow, highlight). Light comes from the top-left.
Flat shading, no gradients, no anti-aliasing, no dithering, no blur, no glow.
The background must be alpha 0 (fully transparent PNG). Every pixel outside the character
must have alpha 0, and every pixel of the character must have alpha 255 (no semi-transparent pixels).
Do NOT draw a checkerboard pattern or any background color to represent transparency.
No ground shadow, no text, no border.
Use the attached warrior sprite as the style reference: same head size,
same body proportions, same outline color, same shading style.

Character: fantasy DRUID.
A crown of small brown twigs with 2-3 tiny leaves on top of the bare head (no hood),
long teal-green robe reaching the feet with a ragged leaf-shaped hem,
a brown rope belt, bare feet,
holding a crooked wooden staff taller than the body, with a small green sprout of 2 leaves at the top.
Main color: teal / sea green. Accent: brown wood and bright leaf green.
```

### ③ idle
```
Using the attached character exactly as the design reference
(same colors, same proportions, same outline, same size),
create a horizontal sprite sheet of 4 frames, each frame a 32x32 cell,
total 128x32 pixels, arranged left to right with no gaps or padding.

Idle breathing loop, facing RIGHT, standing still, feet never move:
frame 1: neutral pose.
frame 2: torso and head 1 pixel lower (breathing out), the sprout leaves on the staff tilt 1 pixel backward.
frame 3: same as frame 2, eyes closed (blink, 1-pixel line).
frame 4: back to neutral, the sprout leaves return to their original position.
The staff stays in the same position in every frame.
Only the torso/head bob, the sprout leaves and the eyes change. Feet stay fixed on the bottom row.

Pixel art, crisp square pixels, max 14 colors, flat shading,
no anti-aliasing, no dithering, no blur, no glow, no text, no border.
The background must be alpha 0 (fully transparent PNG). Every pixel outside the character
must have alpha 0, and every pixel of the character must have alpha 255 (no semi-transparent pixels).
Do NOT draw a checkerboard pattern or any background color to represent transparency.
```

### ④ rest: 앉아서 작은 새와 놀기
```
Using the attached character exactly as the design reference
(same colors, same proportions, same outline, same head size),
create a horizontal sprite sheet of 4 frames, each frame a 32x32 cell,
total 128x32 pixels, arranged left to right with no gaps or padding.

Resting loop, side view facing RIGHT: the druid sits on the ground with legs folded,
the staff lying on the ground behind, one hand held out in front with the palm up.
A tiny round bird (about 4x3 pixels, soft yellow with a 1-pixel orange beak) is on the palm.
The robe rests on the bottom row of the cell.
The druid's body, legs and staff never move in any frame. The druid smiles with eyes closed.
frame 1: bird sitting on the palm.
frame 2: bird hops 2 pixels up above the palm, wings as 1 pixel raised.
frame 3: bird lands back on the palm, beak open (chirp).
frame 4: bird sitting on the palm, head turned to face the druid, the druid's head tilts 1 pixel.
Only the bird and the druid's head tilt change.

Pixel art, crisp square pixels, max 16 colors including the bird, flat shading,
no anti-aliasing, no dithering, no blur, no glow, no text, no music note symbols, no border.
Everything (character and props) must fit inside each 32x32 cell.
The background must be alpha 0 (fully transparent PNG). Every pixel outside the character
and the props must have alpha 0, and every drawn pixel must have alpha 255 (no semi-transparent pixels).
Do NOT draw a checkerboard pattern or any background color to represent transparency.
```
