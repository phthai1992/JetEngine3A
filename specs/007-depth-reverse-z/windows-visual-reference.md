# Windows visual reference — what it shows and why

**Image**: [windows-visual-reference.png](windows-visual-reference.png) —
1280×720, D3D12, Automation configuration, captured with
`JetEngineSandbox.exe --automation --capture-triangle`.

This supersedes `specs/006-render-scene-boundary/windows-visual-reference.png`,
which recorded a non-overlapping arrangement. The 006 capture stays in history
as the record of what 006 verified.

## The winner, predicted before the frame was drawn

Hand-computed in the comment beside the placements in
`Projects/Sandbox/Source/Sandbox/Private/SandboxGameInstance.cpp`, from the
viewpoint at the origin, a one-radian vertical field of view, and a 0.1 / 1000
depth range:

| Item | View depth | NDC depth (reverse-Z) | Screen |
|---|---|---|---|
| First drawable | Z = 3 | 0.033237 | large triangle, apex NDC (−0.069, +0.580), base edge y = −0.153 |
| Second drawable | Z = 6 | 0.016568 | small triangle, apex NDC (+0.051, +0.076), base edge y = −0.290 |

**The first drawable wins.** Reverse-Z keeps the greater depth value and
0.033237 > 0.016568, so wherever the two overlap the frame shows the nearer
item.

## What the image confirms

The second drawable's apex sits at NDC y = +0.076, well above the first
drawable's base edge at y = −0.153, and between those two lines its whole
width lies inside the first drawable's silhouette (at y = 0, first spans
x ∈ [−0.232, +0.094] and second spans [+0.030, +0.073]).

In the capture, the small triangle appears **only below the large triangle's
base edge** — the band from screen y ≈ 333 to y ≈ 415 where its upper two
thirds would be is drawn by the large triangle instead. That hidden portion is
the occlusion: the near item is drawn where they overlap, and the far item's
protruding lower third proves it is still there and still being drawn.

Both triangles carry the same per-corner gradient, so the item that wins an
overlap is the one whose gradient survives there. A single flat colour would
have made the union of two overlapping opaque items identical whichever one
won, and this image would have proved nothing about occlusion.

Measured against the prediction, at 1280×720 (NDC → pixels: x·640 + 640,
360 − y·360):

| Feature | Predicted | Observed |
|---|---|---|
| Large apex | (597, 151) | ≈ (597, 152) |
| Large base edge | y = 415, x ∈ [464, 728] | ≈ y 415, x 466…728 |
| Small base edge | y = 464, x ∈ [607, 739] | ≈ y 464, x 610…738 |
| Small apex | (673, 333) — **hidden** | not visible |

## Resize

The arrangement's overlap is aspect-independent: changing the aspect ratio
scales both items' NDC x by the same factor, so the containment that produces
the overlap is preserved at every extent the reload gate produces
(960×540 through 1152×636).
