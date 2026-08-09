# 알고리즘별 입출력 스키마

`spec/CONTRACT.md` 의 `input` / `output` 자리에 무엇이 들어가는지 26개 전부를 여기서 못박는다.
**여섯 개 언어가 서로를 보지 않고 구현해도 같은 답이 나와야 하므로, 애매한 자리는 전부 타이브레이크를
명시한다.** 애매하게 남겨두면 여섯 개가 여섯 가지로 푼다.

공통 규약: 정점은 `0`-기반. 그래프는 `{"n": 정점수, "edges": [[u,v,w], ...]}`. 무향 그래프도
간선을 한 번만 적는다(양방향 취급). 모든 수는 정수. 빈 결과는 `[]`.

`ns` 계측 구간은 각 항목의 **"잰다"** 줄이 정의한다.

---

## sorting

### `mergesort` / `quicksort`
- input: `{"a": [int, ...]}`
- output: `{"sorted": [int, ...]}` — 비내림차순
- 잰다: 정렬 함수 호출 전체 (입력 배열 복사 포함)
- quicksort 는 median-of-3 피벗 + 작은 구간(≤16) 삽입정렬. 최악 O(n²) 회피가 목적이다.

## arithmetic

### `karatsuba`
- input: `{"x": "10진 문자열", "y": "10진 문자열"}` — 부호 없음, 선행 0 없음
- output: `{"product": "10진 문자열"}`
- 잰다: 문자열 → 자리수 배열 변환부터 결과 문자열 생성 직전까지
- 언어 내장 bignum 사용 금지(Python `int`, Java `BigInteger`). 직접 구현해야 비교가 성립한다.

### `fast-exponentiation`
- input: `{"base": int, "exp": int, "mod": int}` — `mod` ≥ 2
- output: `{"result": int}` — `base^exp mod mod`
- 잰다: 거듭제곱 루프 전체. 곱셈은 64비트 오버플로를 피하도록 `__int128`/`u128`/`Math.multiplyHigh`
  또는 mulmod 를 쓴다. `mod` 는 2³¹ 미만으로 벡터를 제한해 모든 언어가 64비트로 안전하게 처리한다.

## backtracking

### `n-queens`
- input: `{"n": int}`
- output: `{"count": int, "first": [int, ...]}` — `first` 는 **사전순 최초** 해의 열 배치
  (`first[r]` = r행 퀸의 열). 해가 없으면 `[]`.
- 잰다: 탐색 전체

### `subset-sum-backtracking`
- input: `{"a": [int, ...], "target": int}` — 양의 정수
- output: `{"exists": bool, "subset": [int, ...]}` — `subset` 은 **인덱스** 오름차순,
  여러 해가 있으면 **인덱스 수열이 사전순으로 가장 작은 것**. 없으면 `[]`.
- 잰다: 탐색 전체 (가지치기 포함)

### `text-segmentation`
- input: `{"text": "소문자 a-z", "dict": ["...", ...]}`
- output: `{"splittable": bool, "words": ["...", ...]}` — 가능하면 **첫 단어가 가장 짧은**
  분할, 동률이면 다음 단어가 가장 짧은 것(재귀적). 불가능하면 `[]`.
- 잰다: 메모이제이션 초기화부터 분할 확정까지

## dp

### `lis`
- input: `{"a": [int, ...]}`
- output: `{"length": int, "sequence": [int, ...]}` — **부분수열의 값**을 순서대로 담는다
  (인덱스가 아니다). 값은 **엄격 증가**. 여러 해가 있으면 **인덱스 수열이 사전순 최소**인 해를
  고르고, 그 해의 *값*을 출력한다.
  > 이 두 문장을 나눠 쓴 이유: 원래는 "엄격 증가하는 수열, 인덱스 사전순 최소" 한 줄이었는데
  > 값과 인덱스 둘 다 엄격 증가라 어느 쪽을 출력하는지가 정해지지 않았다. 6개 구현 중 5개는
  > 값으로, 1개는 인덱스로 읽었다. 골든 파일이었다면 "C가 틀렸다"로 끝났을 텐데, 상호일치
  > 게이트라 스펙이 덜 쓰였다는 게 드러났다.
- 잰다: O(n log n) patience 알고리즘 전체 (역추적 포함)

### `edit-distance`
- input: `{"s": "...", "t": "..."}` — ASCII
- output: `{"distance": int}` — 삽입/삭제/치환 비용 각 1
- 잰다: DP 테이블 채우기 전체

### `lcs`
- input: `{"s": "...", "t": "..."}`
- output: `{"length": int, "lcs": "..."}` — 여러 해 중 **사전순 최소** 문자열
- 잰다: DP + 역추적

### `matrix-chain`
- input: `{"dims": [int, ...]}` — 길이 n+1, 행렬 i 는 `dims[i] x dims[i+1]`
- output: `{"cost": int, "split": [[i, j, k], ...]}` — `split` 은 (i,j) 사전순 정렬,
  `k` 는 최적 분할점(동률이면 **가장 작은 k**)
- 잰다: DP 전체

### `knapsack-01`
- input: `{"items": [[weight, value], ...], "capacity": int}`
- output: `{"value": int, "chosen": [int, ...]}` — 선택 인덱스 오름차순, 동률이면 사전순 최소
- 잰다: DP + 역추적

### `subset-sum-dp`
- input: `{"a": [int, ...], "target": int}`
- output: `{"exists": bool, "subset": [int, ...]}` — `subset-sum-backtracking` 과 **동일한**
  타이브레이크(인덱스 사전순 최소). 두 알고리즘의 출력은 같은 벡터에서 일치해야 한다.
- 잰다: DP 전체

## greedy

### `huffman`
- input: `{"freq": [[symbol_int, count], ...]}` — `symbol_int` 유일, `count` ≥ 1
- output: `{"total_bits": int, "lengths": [[symbol_int, code_len], ...]}` —
  `lengths` 는 symbol 오름차순. **코드 자체가 아니라 길이**를 낸다(트리 모양은 동률에서
  갈리지만 길이 다중집합은 유일하다 — 이게 6개 언어를 일치시키는 유일한 방법).
- 잰다: 힙 구축부터 길이 확정까지

### `interval-scheduling`
- input: `{"intervals": [[start, end], ...]}` — `start < end`
- output: `{"count": int, "chosen": [int, ...]}` — 선택 인덱스 오름차순.
  종료시각 오름차순, 동률이면 시작시각 오름차순, 그래도 동률이면 **입력 인덱스 오름차순**으로 선택.
- 잰다: 정렬 + 스캔

### `fractional-knapsack`
- input: `{"items": [[weight, value], ...], "capacity": int}`
- output: `{"value_x1000": int}` — 최대 가치를 **1000배 한 뒤 내림**(부동소수 금지 규칙).
- 잰다: 정렬 + 담기

## graph

### `bfs` / `dfs`
- input: `{"graph": {"n": int, "edges": [[u,v,w], ...]}, "source": int, "directed": bool}`
- output: `{"order": [int, ...], "dist": [int, ...]}` — `order` 는 방문 순서.
  인접 리스트는 **정점 번호 오름차순**으로 정렬해 순회한다(이 정렬이 없으면 순서가 언어마다 다르다).
  도달 불가는 `dist = -1`. `dfs` 는 재귀 대신 명시적 스택을 쓰되 전위 순서를 낸다.
- 잰다: 인접 리스트 구축부터 순회 완료까지

### `topological-sort`
- input: `{"graph": {...}, "directed": true}`
- output: `{"acyclic": bool, "order": [int, ...]}` — 유효 순서가 여럿이면
  **사전순 최소**(진입차수 0 정점 중 가장 작은 번호를 먼저). 순환이면 `order: []`.
- 잰다: 차수 계산부터 완료까지

### `scc-tarjan`
- input: `{"graph": {...}, "directed": true}`
- output: `{"count": int, "components": [[int, ...], ...]}` — 각 성분 내부는 오름차순,
  성분들은 **첫 원소 기준 오름차순**으로 정렬해서 낸다.
- 잰다: 전체

## shortest-path

### `dijkstra`
- input: `{"graph": {...}, "source": int, "directed": bool}` — 가중치 ≥ 0
- output: `{"dist": [int, ...]}` — 도달 불가는 `-1`
- 잰다: 인접 리스트 + 이진 힙 전체. **인접행렬 O(V²) 구현은 계약 위반**.

### `bellman-ford`
- input: `{"graph": {...}, "source": int, "directed": true}` — 음수 가중치 허용
- output: `{"has_negative_cycle": bool, "dist": [int, ...]}` — 음수 순환이면 `dist: []`,
  도달 불가는 `-1`
- 잰다: 완화 라운드 전체

### `floyd-warshall`
- input: `{"graph": {...}, "directed": true}`
- output: `{"has_negative_cycle": bool, "dist": [[int, ...], ...]}` — 도달 불가 `-1`,
  음수 순환이면 `dist: []`
- 잰다: 삼중 루프 전체

## mst

### `kruskal` / `prim`
- input: `{"graph": {...}}` — 무향, 연결이 아닐 수 있음
- output: `{"total_weight": int, "components": int}` — 최소 신장 **숲**의 총 가중치와
  연결 성분 수. (간선 집합은 동률에서 갈리므로 내지 않는다.)
- 잰다: kruskal 은 정렬+union-find 전체, prim 은 힙 전체. 두 출력은 항상 일치해야 한다.

## flow

### `edmonds-karp`
- input: `{"graph": {...}, "source": int, "sink": int}` — 유향, 용량 ≥ 0
- output: `{"max_flow": int, "min_cut": [int, ...]}` — `min_cut` 은 잔여 그래프에서
  source 로부터 도달 가능한 정점 집합, 오름차순.
- 잰다: 잔여 용량 구조 구축부터 증가 경로 소진까지
