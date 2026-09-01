# overlay

경로 시각화 코드는 여기에 둔다.

아직 비어 있다. 엔진에서 점 목록을 읽게 된 뒤:

- 선택(또는 전체) 지상 유닛의 충돌 상자
- `short_path` 폴리라인, `path->next` 강조
- `long_path` 리전 중심 (흐리게)
- `movement_state` 이름과 막힘 카운터

색 약속은 `docs/PLAN.md` 시각화 절을 따른다.

BWAPI `onFrame` 그리기가 가능하면 이 폴더의 모듈을 봇으로 링크한다. 먼저 검증만 할 때는 `openbw/ui` 또는 `bwapi` GameUpdate 쪽에 임시로 그려도 된다. 그때도 설명은 여기 README에 남긴다.
