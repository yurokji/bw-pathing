# 설명 페이지 "같은 명령, 두 가지 길찾기"

로스트템플에서 드라군 96기를 움직인 실제 엔진 기록을 나란히 재생하는 페이지입니다. 영상(`overlay/video/`)도 이 기록을 씁니다.

`index.html`이 같은 폴더의 `flow.json`, `orig-one.json`, `orig-stuck.json`, `orig-all.json`을 읽습니다. 이 데이터는 `overlay/bench-out/explain/`에 생기며 git에 넣지 않습니다.

저장소 루트에서 차례대로 실행합니다(Git Bash).

```
W=overlay/bench-out/explain; mkdir -p $W/rec/t0 $W/rec/t1 $W/rec/all $W/rec2; echo 3 > $W/rec/k.txt
cp bwapi/build/bin/flowbench.exe $W/rec/fb.exe; cp bwapi/build/bin/flowbench.exe $W/rec2/fb.exe
R() { FLOWBENCH_SEED_ONLY=1 $W/rec/fb.exe bwapi-run bwapi-run/maps --maps "(4)Lost Temple.scm" --scen eight96 --seeds 2 "$@"; }
R --modes 0 --trace $W/rec/t0
R --modes 1 --trace $W/rec/t1
FLOWBENCH_SNAP="120,0,0,4096,4096,900,2" R --modes 1 2> $W/rec/snap.txt
FLOWBENCH_DBG_UNIT=3 FLOWBENCH_DBG_FRAMES=8,2200 R --modes 1 2> $W/rec/dbg.txt
python overlay/explain/1-first.py
python overlay/explain/2-aims.py
python overlay/explain/3-record.py
python overlay/explain/4-pack.py
cp overlay/explain/index.html $W/
```

| 파일 | 하는 일 |
|---|---|
| `1-first.py` | 지형과 두 모드의 첫 기록을 `rec.json`으로 묶습니다. |
| `2-aims.py` | 96기 모두의 조준점을 기록해 `rec.json`에 더합니다. |
| `3-record.py` | 재명령 방식별(없음, 막힌 유닛 1초마다, 전원 2초마다) Original과 Flow를 네 번씩 돌립니다. |
| `4-pack.py` | 페이지가 읽는 JSON 네 개를 만듭니다. CPU 시간은 프레임마다 네 번의 중앙값을 더한 것이라, 다시 녹화하면 조금 달라집니다. |
