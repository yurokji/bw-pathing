# 영상 "드라군은 액체다" 만들기

결과물은 `overlay/bench-out/video/`에 생기며 git에 넣지 않습니다. 게임에서 꺼낸 그림(`shot/`)도 마찬가지입니다.

| 파일 | 하는 일 |
|---|---|
| `script.py` | 대본(자막, 읽는 말, 쉬는 시간), 말풍선(`BUBBLES`)과 화면 설명. 실행하면 `script.md`를 만듭니다. |
| `voice.py`, `voice.ps1` | 이 컴퓨터의 한국어 음성(Heami)으로 읽고 `timeline.json`, `voice.wav`, `subtitles.srt`를 만듭니다. |
| `shot.py` | `flowshot`이 꺼낸 게임 그림을 페이지용으로 바꾸고, 합성한 화면을 엔진이 직접 그린 화면과 비교합니다. |
| `scenes.js`, `video.html` | 시각 `t`의 화면을 그리는 `render(t)`. |
| `score.py` | 드라군 한 기가 방향마다 매긴 점수. 엔진이 받은 값(`FLOW_DBG_NB=1`)으로 다시 계산해 엔진의 선택과 같은지 확인합니다. |
| `facts.py` | 출구 폭, 걸음, 서 있던 시간, 동전 던지기를 기록에서 계산합니다(`facts.json`). |
| `ablate.py`, `ablate.patch` | 규칙을 하나씩 끈 비교(`rules.json`). 원본은 고치지 않고, 패치를 적용한 사본으로 만든 `bench-out/ablate/fb.exe`를 씁니다. |
| `sfx.py` | 드라군 대답 소리를 화면에 맞춰 목소리 아래에 섞습니다(`mix.wav`). 화면이 그리는 재명령 횟수를 프레임마다 읽어 시점을 정합니다. 소리 파일(`bench-out/video/dragoon-sfx/`)은 git에 넣지 않습니다. |
| `focus.py` | 장면의 주인공(따라가는 드라군, 말하는 드라군, 조준점)이 늘 화면 안쪽에 있는지 검사합니다. |
| `thumb.py` | 썸네일 세 가지(`thumb-a.jpg` 등, 1280×720). |
| `youtube.py` | 제목, 설명, 키워드(`youtube.md`). 챕터 시간은 지금 영상에 맞춰 넣습니다. |
| `look.py` | `look.py out.png 3 in1@2 ...`: 원하는 순간만 모아 보기. `in1@2?`는 화면에 있는 드라군 번호도 알려 줍니다(말풍선을 붙일 때). |
| `render.py` | `stills [id..]`는 줄마다 한 장, `video`는 전체 영상 `dragoon.mp4`. |

```
ninja -C bwapi/build flowshot
SDL_AUDIODRIVER=dummy FLOWSHOT=overlay/bench-out/video/shot/flow FLOWBENCH_SEED_ONLY=1 bwapi/build/bin/flowshot.exe bwapi-run bwapi-run/maps --maps "(4)Lost Temple.scm" --scen eight96 --seeds 2 --modes 1
   (one: --modes 0,  stuck: --modes 0에 FLOWBENCH_RECLICK=stuck:24)
python overlay/video/shot.py
FLOWBENCH_DBG_UNIT=3 FLOWBENCH_DBG_FRAMES=8,1700 FLOW_DBG_NB=1 FLOWBENCH_SEED_ONLY=1 bwapi/build/bin/flowbench.exe bwapi-run bwapi-run/maps --maps "(4)Lost Temple.scm" --scen eight96 --seeds 2 --modes 1 2> dbg.txt
python overlay/video/score.py dbg.txt
python overlay/video/facts.py && python overlay/video/ablate.py
cd overlay/video && python voice.py && python sfx.py && python render.py video && python script.py && python youtube.py && python thumb.py
```

**목소리 바꾸기:** 한 줄씩 녹음해 `own/<id>.wav`로 넣으면(id는 `script.md`에 있습니다) 그 줄은 녹음을 씁니다. 길이가 달라져도 화면과 자막이 맞춰집니다. 넣은 뒤 `python voice.py && python sfx.py && python render.py video`를 실행합니다.

수치의 출처는 `docs/superpowers/specs/2026-12-20-flow-follow-design.md`와 `overlay/bench-out/explain/`의 기록입니다.

## 숏츠 "길 막힌 36번 드라군" (1080×1920, 60fps, 약 57초)

본편에 없던, 처음부터 끝까지 자르지 않은 길찾기입니다. 설명 페이지(`overlay/explain/`)의 드라군과 기록을 그대로 씁니다.

| 파일 | 하는 일 |
|---|---|
| `shorts.js`, `shorts.html` | 시각 `t`의 화면을 그리는 `render(t)`. 36번 비교(8배속), 96기 전부(세 기록, 4배속 고정, 무편집), 결과 순서입니다. |
| `shorts.py` | `stills [초..]`는 정지 화면, `video`는 `bench-out/video/shorts.mp4`. 소리는 기록에 맞춰 합성합니다(도착 한 기가 음 하나). |

```
cd overlay/video && python shorts.py video
```

- `bench-out/explain/`의 JSON 세 개(`flow`, `orig-one`, `orig-stuck`)가 필요합니다.
- `shot.py`가 만든 게임 그림(`bench-out/video/shot/`)이 있으면 창이 실제 게임 화면으로 바뀌었다가 돌아옵니다. 바뀌는 구간은 `shorts.js`의 `SKA`, `SKB`(프레임)입니다. 없으면 설명 페이지의 드라군만 나옵니다.
- 대답 소리(`bench-out/video/dragoon-sfx/`)가 있으면 출발과 첫 재명령에 작게 깔립니다.
- 36번은 한 번만 명령한 Original에서 가장 많이 되돌아선 드라군입니다. 목적지까지 남은 길이 60픽셀 넘게 다시 늘어난 횟수가 6번이고, Flow의 36번은 0번입니다. `stills`가 이 값을 함께 출력합니다.
