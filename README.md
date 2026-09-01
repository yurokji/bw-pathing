# bw-pathing

OpenBW + BWAPI 위에 **브루드워 지상 길찾기(드라군 군집·언덕 꼬임)** 를 시각화하는 작업 저장소입니다.

블리자드 에셋(MPQ, 공식 맵)은 이 저장소에 없습니다. 실행은 로컬 `C:\Users\yurok\dev\bwapi-run` 을 씁니다.

## 레이아웃

```
bw-pathing/
  openbw/     OpenBW 엔진 포크 (서브모듈, branch master)
  bwapi/      BWAPI-for-OpenBW 포크 (서브모듈, branch develop-openbw)
  overlay/    경로 오버레이 — 여기서부터 새로 작성
  docs/       계획·알고리즘 설명
```

## 문서

- [docs/PLAN.md](docs/PLAN.md) — 목표, 구조, 다음 작업 (이어하기용)
- [docs/path-follow-explained.html](docs/path-follow-explained.html) — 이동 상태·조건·시계 (브라우저로 열 것)

## 클론

```
git clone --recurse-submodules https://github.com/yurokji/bw-pathing.git
```

이미 클론했다면:

```
git submodule update --init --recursive
```

## 빌드 (개요)

작업 디렉터리에서:

```
cmake -S bwapi -B bwapi/build -DCMAKE_BUILD_TYPE=Release -DOPENBW_DIR=../openbw -DOPENBW_ENABLE_UI=1
cmake --build bwapi/build --config Release
```

실행은 `C:\Users\yurok\dev\bwapi-run` (MPQ 세 개 + maps + bwapi-data). 자세한 내용은 PLAN.md.

비공식 연구 프로젝트입니다. StarCraft / Brood War는 Blizzard Entertainment의 상표입니다.
