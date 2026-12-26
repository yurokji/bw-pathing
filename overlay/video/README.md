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
| `logo.py` | 채널 로고 세 가지(`logo/logo-a.png` 등, 800×800). 40×40칸 도트 그림이고 게임 그림은 쓰지 않습니다. `logo-sheet.png`는 유튜브처럼 동그랗게 잘라 400, 98, 48px로 본 모습입니다. |
| `banner.py` | 채널 배너(`logo/banner.png`, 2560×1440). 왼쪽은 보이는 게임, 오른쪽은 같은 곳을 엔진이 보는 모습이고, 로고가 앉는 가운데는 비워 둡니다. `banner-sheet.png`는 컴퓨터, 휴대폰, TV에 보일 모습의 예상입니다. |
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

## 숏츠 (1080×1920, 60fps, 약 53초)

본편에 없던, 처음부터 끝까지 자르지 않은 길찾기입니다. 설명은 하지 않습니다. 이름은 셋입니다: 무식한 드라군(Original, 한 번만 명령), 무식한 드라군 연타 강제 이동(Original, 막힌 유닛만 1초마다 다시 명령), 유체역학 드라군(Flow).

| 순서 | 장면 |
|---|---|
| G | 게임 화면. 세 기록을 8배속으로 끝까지, 이름 말고는 아무것도 없습니다. |
| A | 허둥대는 31번 드라군을 확대, 6배속. 아래는 유체역학의 같은 31번입니다. |
| B | 96기 전부, 10배속. 줄마다 카메라가 따로 움직입니다. |
| C | 시상대 |

A, B, C는 설명 페이지(`overlay/explain/`)의 드라군에 표정을 붙인 것입니다. 걷고, 막히고, 되돌아서고, 도착하는 것은 기록 그대로이고, 표정과 말과 폴짝거림은 재미로 넣었습니다.

| 파일 | 하는 일 |
|---|---|
| `shorts-youtube.md` | 올릴 때 쓰는 제목, 설명, 키워드, 설정 |
| `shorts.js`, `shorts.html` | 시각 `t`의 화면을 그리는 `render(t)`. 말풍선은 `SAY`, 큰 글자는 `HA`와 `HAB`에 있습니다. |
| `shorts.py` | `stills [초..]`는 정지 화면, `video`는 `bench-out/video/shorts.mp4`. 소리도 여기서 만듭니다. |

```
cd overlay/video && python shorts.py video
```

- `bench-out/explain/`의 JSON 세 개(`flow`, `orig-one`, `orig-stuck`)가 필요합니다.
- G에는 `shot.py`가 만든 게임 그림(`bench-out/video/shot/`)이 필요합니다. 없으면 `NO GAME PICTURES`라고 알리고 G 없이 만듭니다.
- G의 게임 그림은 원본보다 밝게 그립니다(땅 1.5배, 드라군 1.6배). 원본 그대로는 평균 밝기가 48~51(255 중)이라 뒤의 애니메이션(139) 옆에서 묻힙니다. 맵 전체를 보여줄 때는 드라군을 선 자리에서 최대 2.1배로 크게 그립니다. 위치는 기록 그대로입니다.
- 대답 소리(`bench-out/video/dragoon-sfx/`)가 있으면 출발과 첫 재명령에 작게 깔립니다.
- 31번은 두 기록을 함께 보고 골랐습니다. 유체역학에서 매끄럽게 간 드라군(되돌아선 적이 없고, 막힌 시간 48프레임 이하, 방향을 뒤집은 횟수 10번 이하) 29기 가운데 무식한 쪽에서 가장 멀리 되돌아간(합계 630픽셀) 드라군입니다. 무식한 쪽에서만 보면 36번이 가장 허둥대지만(6번 되돌아섬), 유체역학의 36번도 줄에서 제자리걸음이 많아 비교가 흐려집니다.
- `stills`가 되돌아선 프레임과 도착 시간을 출력합니다.
