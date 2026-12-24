# 영상 "드라군은 왜 끼는가" 만들기

결과물은 `overlay/bench-out/video/`에 생기며 git에 넣지 않습니다. 게임에서 꺼낸 그림(`shot/`)도 마찬가지입니다.

| 파일 | 하는 일 |
|---|---|
| `script.py` | 대본(자막, 읽는 말, 쉬는 시간)과 화면 설명. 실행하면 `script.md`를 만듭니다. |
| `voice.py`, `voice.ps1` | 이 컴퓨터의 한국어 음성(Heami)으로 읽고 `timeline.json`, `voice.wav`, `subtitles.srt`를 만듭니다. |
| `shot.py` | `flowshot`이 꺼낸 게임 그림을 페이지용으로 바꾸고, 합성한 화면을 엔진이 직접 그린 화면과 비교합니다. |
| `scenes.js`, `video.html` | 시각 `t`의 화면을 그리는 `render(t)`. |
| `render.py` | `stills [id..]`는 줄마다 한 장, `video`는 전체 영상 `dragoon.mp4`. |

```
ninja -C bwapi/build flowshot
SDL_AUDIODRIVER=dummy FLOWSHOT=overlay/bench-out/video/shot/flow FLOWBENCH_SEED_ONLY=1 bwapi/build/bin/flowshot.exe bwapi-run bwapi-run/maps --maps "(4)Lost Temple.scm" --scen eight96 --seeds 2 --modes 1
   (one: --modes 0,  stuck: --modes 0에 FLOWBENCH_RECLICK=stuck:24)
python overlay/video/shot.py
cd overlay/video && python voice.py && python render.py video && python script.py
```

**목소리 바꾸기:** 한 줄씩 녹음해 `own/<id>.wav`로 넣으면(id는 `script.md`에 있습니다) 그 줄은 녹음을 씁니다. 길이가 달라져도 화면과 자막이 맞춰집니다. 넣은 뒤 `python voice.py && python render.py video`를 실행합니다.

수치의 출처는 `docs/superpowers/specs/2026-12-20-flow-follow-design.md`와 `overlay/bench-out/explain/`의 기록입니다.
