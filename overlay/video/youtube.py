# youtube.py -> youtube.md: title, description and keywords for the channel BSD쿤, with the chapter times of the current timeline
# The description only makes curious: what comes out in the end, and every number that answers a question, stays in the video.
import json, os
H = os.path.dirname(os.path.abspath(__file__)); T = json.load(open(H + '/../bench-out/video/timeline.json', encoding='utf-8')); t = {l['id']: l['t0'] for l in T}
CH = [('in0', '가장 멍청하다고 소문난 유닛'), ('w1', '이 출구는 몇 드라군짜리일까?'), ('g1', '같은 속도인데 왜 부딪힐까?'), ('c1', '부딪힌 드라군은 무슨 생각을 할까?'), ('f0', 'IQ 300은 뭐가 보일까?'), ('x1', '진짜 비결은 어느 규칙일까?'), ('r1', '그래서 얼마나 빨라졌을까?'), ('q1', '블리자드는 왜 이렇게 안 만들었을까?')]
ch = '\n'.join('%d:%02d %s' % (t[i] // 60, t[i] % 60, n) for i, n in CH); assert all(t[b[0]] - t[a[0]] >= 10 for a, b in zip(CH, CH[1:]))
TAIL = """참고한 자료
OpenBW https://github.com/OpenBW/openbw
Patrick Wyatt의 회고 https://www.codeofhonor.com/blog/the-starcraft-path-finding-hack

※ 썸네일의 방정식은 풀지 않았습니다.
※ 개인 연구 영상이며 Blizzard Entertainment와 관련이 없습니다.

BSD쿤 | 게임 기술 오타쿠"""
V = [
 ('1안. 밈 (추천)', '하지만 드라군이 IQ 300이 된다면 어떨까?', '스타크래프트에서 가장 멍청하다고 소문난 유닛, 드라군.\n몸은 그대로 두고, 길찾기 하나만 바꿔 봤습니다.\n\n그런데 막힌 드라군이 그동안 제자리에서 뭘 하고 있었는지, 코드에 적혀 있었습니다.', '#스타크래프트 #드라군 #게임기술'),
 ('2안. 코드 속 비밀', '막힌 드라군이 제자리에서 하는 짓 (코드에 진짜 있음)', '막힌 드라군은 제자리에서 숫자를 셉니다.\n다 세고 나서 하는 일은 더 이상합니다.\n\n비유가 아닙니다. 코드입니다.', '#스타크래프트 #드라군 #코딩'),
 ('3안. 공학 질문', '이 출구는 정확히 2.151 드라군입니다', '출구의 폭을 드라군으로 재 봤습니다. 2.151 드라군.\n두 기가 나란히 지나갈 수 있는 폭입니다.\n\n그런데 왜 저러고 있을까요?', '#스타크래프트 #드라군 #알고리즘'),
]
KW = 'BSD쿤, 드라군, 멍청한 드라군, 드라군 길찾기, 드라군 IQ 300, 드라군은 액체다, 드라군 버벅, 드라군이 출동하면 어떨까, 스타크래프트, 스타1, 브루드워, 스타크래프트 리마스터, 프로토스, 로스트템플, 스타크래프트 실험, 스타크래프트 상식, 길찾기 알고리즘, 경로추종, 플로우 필드, 군중 시뮬레이션, 게임 기술, 게임 개발, 게임 인공지능, 코딩, StarCraft pathfinding, Brood War dragoon, flow field, OpenBW'
assert len(KW) <= 500
o = ['# 유튜브 제목, 설명, 키워드 (BSD쿤)', '', '`python youtube.py`가 만든 문서입니다. 썸네일은 A안(`thumb-a.jpg`, "드라군은 액체다")입니다.', '']
for n, ti, lead, tag in V:
    d = '\n\n'.join((lead, ch, TAIL, tag)); assert len(ti) <= 100 and len(d) < 5000
    o += ['## ' + n, '', '**제목** (%d자)' % len(ti), '', '```', ti, '```', '', '**설명**', '', '```', d, '```', '']
o += ['## 키워드 (공통, %d자, 한도 500자)' % len(KW), '', '```', KW, '```', '']
open(H + '/youtube.md', 'w', encoding='utf-8').write('\n'.join(o)); print('\n'.join(o[:34])); print(len(KW))
