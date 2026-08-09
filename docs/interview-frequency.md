# 26개 알고리즘 vs 실제 코딩 인터뷰/코딩테스트 출제 빈도

이 문서는 `spec/algorithms.json`에 정의된 26개 알고리즘(Erickson's Algorithms 교재 기반)이
실제 코딩 인터뷰(주로 미국/글로벌 빅테크, LeetCode 생태계)와 한국 코딩테스트(삼성/카카오/네이버/
라인/쿠팡)에서 얼마나 자주 등장하는지 조사한 결과다.

**증거 등급에 대한 유의사항**: 아래 tier(HIGH/MEDIUM/LOW)는 대부분 정성적 판단이다. LeetCode는
회사별 태그 빈도 통계를 공식적으로 공개하지 않으며(과거 "Frequency" 열은 Premium 구독자 전용이고
그마저도 최근 데이터는 아님), 여기서 인용하는 수치(예: "그래프 30%, 트리 25%, DP 20%")는 특정
커뮤니티 게시글(Reddit 등)의 자체 집계이지 LeetCode/기업의 공식 통계가 아니다. 이런 수치는 본문에서
**"일화적(anecdotal) 근거"**로 명시한다. 반대로 "이 알고리즘이 어떤 이름난 문제의 근간이다"라는
매핑 자체는 검증 가능한 사실이다(그 문제가 실제로 존재하고, 그 알고리즘 없이는 최적해가 안 나온다는
것은 확인 가능하므로). "가장 많이 등재된 리스트(Blind 75/NeetCode 150/Grind 75)에 있다"는 것도
"가장 많이 물어본다"의 직접 증거는 아니고, 그 리스트 제작자가 커뮤니티 보고를 종합해 큐레이션했다는
간접 증거로만 취급했다.

---

## 요약 표 (26행)

| id | chapter | tier | 이 알고리즘이 근간이 되는 대표 문제 |
|---|---|---|---|
| `mergesort` | Recursion | **HIGH** | Sort a Linked List(LC148, merge sort 요구), Count of Smaller Numbers After Self(LC315), Reverse Pairs(LC493) — 전부 merge 단계에서 카운팅을 끼워 넣는 변형. "O(n log n) 정렬을 직접 구현하라"는 요구 자체도 흔함(Microsoft가 후보에게 Merge/Quick Sort 중 최소 하나를 기대한다고 명시). |
| `quicksort` | Recursion | **HIGH** | Kth Largest Element in an Array(LC215, Uber/Amazon 출제 보고) — quickselect가 quicksort의 partition을 재사용. Sort Colors(LC75, Dutch flag partition), Sort an Array(LC912). |
| `karatsuba` | Recursion | **LOW** | Multiply Strings(LC43)는 grade-school multiplication으로도 풀리며 karatsuba를 요구하지 않음. Karatsuba 자체를 화이트보드에 구현하라는 요청은 Quora 등에서 "Google 인터뷰에도 굳이 몰라도 된다"는 반응이 중론 — 존재는 하나 직접 출제는 드묾. |
| `fast-exponentiation` | Recursion | **MEDIUM** | Pow(x, n)(LC50, binary exponentiation) — 여러 준비 자료에서 "필수 classic medium"으로 꼽힘. Super Pow(LC372), modular exponentiation 기반 암호 관련 문제. Blind75/NeetCode150 필수 목록에는 없으나 개별 준비 사이트(AlgoMonster 등)에서 반복 언급됨. |
| `n-queens` | Backtracking | **MEDIUM** | N-Queens(LC51/52) 자체가 문제명. Meta 인터뷰에서 출제 보고(Taro). backtracking 패턴 교육용으로 자주 인용되지만, Subsets/Combination Sum류보다는 직접 출제 빈도가 낮다는 것이 중론. |
| `subset-sum-backtracking` | Backtracking | **HIGH** | Subsets(LC78), Combination Sum(LC39), Partition Equal Subset Sum의 brute-force 버전, Word Search(LC79)와 함께 "10~12개 핵심 패턴" 목록에 backtracking(permutations/subsets/recursion depth)이 명시적으로 포함됨. |
| `text-segmentation` | Backtracking | **HIGH** | Word Break(LC139)·Word Break II(LC140) — "문자열을 사전 단어로 분할 가능한가"는 메모이제이션 backtracking의 교과서적 예. NeetCode 150의 1-D DP 카테고리에 포함. |
| `lis` | Dynamic Programming | **MEDIUM** | Longest Increasing Subsequence(LC300) 자체, Russian Doll Envelopes(LC354), Number of Longest Increasing Subsequence(LC673), Maximum Length of Pair Chain(LC646). "1000개 문제 중 가장 흥미로운 문제"라는 평가가 있을 정도로 유명하지만 실제 출제 빈도 데이터는 확인 안 됨(일화적). |
| `edit-distance` | Dynamic Programming | **HIGH** | Edit Distance(LC72) 자체 — Dropbox·Google 출제 보고. 2D DP를 가르치는 핵심 예제로 FAANG 준비 가이드 다수가 "필수"로 명시. |
| `lcs` | Dynamic Programming | **HIGH** | Longest Common Subsequence(LC1143), Longest Palindromic Subsequence(LC516), Delete Operation for Two Strings(LC583), Shortest Common Supersequence(LC1092) — 전부 LCS 테이블 변형. |
| `matrix-chain` | Dynamic Programming | **LOW** | 직접 대응하는 유명 LeetCode 문제가 없음. interval DP 계열(Burst Balloons LC312, Minimum Cost Tree From Leaf Values LC1130)이 사고방식은 이어받지만 "행렬 곱셈 순서 최적화"라는 원형 그대로는 거의 안 나옴 — CS 교과서/대학 강의에서는 여전히 표준 예제. |
| `knapsack-01` | Dynamic Programming | **HIGH** | Partition Equal Subset Sum(LC416), Target Sum(LC494), Ones and Zeroes(LC474), Last Stone Weight II(LC1049) — 전부 0/1 knapsack의 변형. 다수 준비 자료가 "DP 학습에 반드시 필요한 문제"로 지정. |
| `subset-sum-dp` | Dynamic Programming | **HIGH** | Partition Equal Subset Sum(LC416)이 사실상 subset-sum-dp 그 자체(boolean 0/1 knapsack). Target Sum(LC494)도 부호 배정을 subset-sum으로 환원. `knapsack-01`과 근본적으로 같은 패턴이라 두 id가 겹치는 문제 풀을 공유. |
| `huffman` | Greedy | **LOW** | Huffman 인코딩 트리 구축 자체가 Amazon·Google 온사이트에서 출제된 사례가 검색됨(jointaro, LeetCode discuss). 다만 사례 수가 적고, 힙/그리디를 테스트하고 싶을 때는 Task Scheduler(LC621)·Meeting Rooms류를 더 자주 씀 — huffman 원형은 상대적으로 드묾. |
| `interval-scheduling` | Greedy | **HIGH** | Merge Intervals(LC56, Amazon/Meta/Stripe 출제 보고), Meeting Rooms I/II(LC252/253, Google 변형 보고), Non-overlapping Intervals(LC435), Insert Interval(LC57) — "정렬 후 끝나는 시간 기준으로 그리디 선택"이라는 동일 증명이 반복 재사용됨. |
| `fractional-knapsack` | Greedy | **LOW** | 분할 가능한 아이템을 다루는 LeetCode 문제가 사실상 없음(배열 기반 문제 특성상 "쪼갤 수 있는 아이템"이 자연스럽지 않음). Exchange argument 증명 교육용으로는 GeeksforGeeks 등에서 "널리 다뤄진다"는 언급이 있으나, 이는 코스/교과서 인용이지 실제 면접 출제 근거는 아님 — 일화적 근거만 있고 뒷받침 자료가 약함. |
| `bfs` | Graphs | **HIGH** | Number of Islands(LC200, Meta/Google/LinkedIn 출제 보고), Word Ladder(LC127, Google/LinkedIn 출제 보고), Rotting Oranges(LC994), 이진트리 level-order traversal. Reddit 기반 일화적 통계에서 "그래프가 라운드의 약 30%"로 언급됨(비공식). |
| `dfs` | Graphs | **HIGH** | 이진트리 traversal(inorder/preorder/postorder), Number of Islands, Course Schedule의 cycle detection, Clone Graph(LC133). Backtracking 문제 다수가 내부적으로 DFS. |
| `topological-sort` | Depth-First Search | **HIGH** | Course Schedule(LC207)·Course Schedule II(LC210) — Google/LinkedIn 출제 보고, "identify and solve topological sort questions" 가이드가 별도로 존재할 만큼 정형화된 패턴. Alien Dictionary(LC269). |
| `scc-tarjan` | Depth-First Search | **LOW** | LeetCode에 SCC를 직접 묻는 정형 문제가 없음. Critical Connections in a Network(LC1192, bridge-finding)가 Tarjan 계열 DFS-low-link 아이디어를 쓰지만 SCC 자체는 아님 — 경쟁 프로그래밍(Codeforces류)에서는 흔하지만 인터뷰에서는 드묾. |
| `dijkstra` | Shortest Paths | **HIGH** | "가장 실용적이라 가장 흔히 물어보는 최단경로 알고리즘"이라는 평가(scale.jobs 등 다수 소스 일치). Network Delay Time(LC743), Path With Minimum Effort(LC1631), Cheapest Flights Within K Stops(LC787, 변형). |
| `bellman-ford` | Shortest Paths | **MEDIUM** | "Dijkstra보다 덜 흔하지만 음수 가중치가 명시될 때 등장"(다수 소스 일치). Cheapest Flights Within K Stops(LC787)는 사실상 k번 relax하는 Bellman-Ford 변형. |
| `floyd-warshall` | All-Pairs Shortest Paths | **MEDIUM** | Find the City With the Smallest Number of Neighbors at a Threshold Distance(LC1334), Evaluate Division(LC399, multi-source 변형). "모든 쌍 최단경로 또는 조밀 그래프·음수간선일 때 선호"라는 설명이 여러 소스에서 일치. |
| `kruskal` | Minimum Spanning Trees | **MEDIUM** | Min Cost to Connect All Points(LC1584) — Kruskal/Prim 둘 다로 풀이 가능한 대표 문제로 다수 소스에 인용. Connecting Cities With Minimum Cost(LC1135). Union-Find(아래 갭 목록 참고)와 항상 짝을 이뤄 출제됨. |
| `prim` | Minimum Spanning Trees | **MEDIUM** | 위와 동일하게 Min Cost to Connect All Points(LC1584)의 대안 풀이. NeetCode 150의 "Advanced Graphs" 카테고리에 MST가 포함됨. |
| `edmonds-karp` | Maximum Flows | **LOW** | "표준 그래프 순회·최단경로 알고리즘보다 더 고급이고 훨씬 드물게 테스트된다"는 평가(LeetCode discuss 다수 일치). Bipartite Matching류 문제가 이론적으로 flow와 연결되나 실제로는 backtracking/그리디로 더 자주 풀림. |

**tier 집계**: HIGH 13개, MEDIUM 7개, LOW 6개.

---

## 갭 목록 — 26개가 커버하지 못하는 고빈도 인터뷰 기법

이 목록이 매핑만큼 중요하다는 게 이번 조사의 핵심 결론이다. 아래 기법들은 검색된 모든 소스
(Blind 75/NeetCode 150/Grind 75 카테고리 구성, "10~12개 핵심 패턴" 요약, LeetCode Top Interview
150)에서 반복적으로 최상위 빈도 항목으로 꼽히는데, Erickson 교재 기반 26개 목록에는 **하나도
없다.**

| 기법 | 왜 고빈도인가 (근거) | 대표 문제 |
|---|---|---|
| **Two Pointers** | Blind 75/NeetCode 150 필수 카테고리(NeetCode 150에 5문제 배정). 배열/문자열 문제의 기본 최적화 기법. | Two Sum II, 3Sum, Container With Most Water, Trapping Rain Water |
| **Sliding Window** | "10~12개 핵심 패턴" 목록 2위로 명시. NeetCode 150에 6문제 배정. | Longest Substring Without Repeating Characters(Netflix/Microsoft 출제 보고), Minimum Window Substring, Sliding Window Maximum |
| **Monotonic Stack** | NeetCode 150 Stack 카테고리(7문제)의 핵심 부분집합. 배열에서 "다음으로 더 큰/작은 원소"류 문제의 표준 해법. | Daily Temperatures, Largest Rectangle in Histogram, Next Greater Element |
| **Trie** | Blind 75 대비 NeetCode 150이 확장한 6개 영역 중 하나(1→3문제). 자동완성/사전 계열 문제의 표준 자료구조. | Implement Trie, Word Search II, Design Add and Search Words Data Structure |
| **Union-Find (독립 주제로서)** | `kruskal` 항목이 내부적으로 Union-Find를 쓰지만, Union-Find 자체가 최적해인 문제군이 따로 크다. LeetCode discuss에서 BFS/DFS/Topological Sort와 나란히 핵심 그래프 패턴으로 거론됨. | Number of Provinces, Redundant Connection, Accounts Merge, Number of Islands II |
| **Binary Search (일반, "정답을 이분탐색"이 아니어도)** | 26개 목록에 순수 검색 알고리즘이 전무함. 프로그래머스 고득점 Kit에도 "이분 탐색"이 별도 유형으로 존재하고, 백준 단계별 풀이도 이분탐색을 그래프/DP와 동급 빈도로 취급. | Search in Rotated Sorted Array, Find Peak Element, Median of Two Sorted Arrays |
| **Binary Search on Answer** | 위 항목의 상위 개념으로, "2025년 트렌드 패턴"으로 명시 인용됨(LeetCode 준비 자료). | Koko Eating Bananas, Capacity To Ship Packages Within D Days, Split Array Largest Sum |
| **Heap / Priority Queue / Top-K** | Blind 75 카테고리 중 하나(Heap), NeetCode 150에 7문제 배정. "Kth Largest Element"(Uber/Amazon 출제 보고)가 quickselect뿐 아니라 heap으로도 표준 풀이. | Kth Largest Element in a Stream, Top K Frequent Elements, Merge k Sorted Lists, Find Median from Data Stream |
| **Linked List 조작(역순·사이클 탐지·빠른/느린 포인터)** | Blind 75 카테고리(Linked List), NeetCode 150에 11문제 배정 — 26개 중 어떤 항목도 연결리스트를 다루지 않음. | Reverse Linked List, Linked List Cycle(Floyd's), Merge Two Sorted Lists, LRU Cache |

**요약**: 26개 알고리즘은 "정렬/재귀/백트래킹/DP/그리디/그래프/최단경로/MST/최대유량"이라는
Erickson 교재의 챕터 구조를 그대로 반영하고 있어 **대학 알고리즘 강의 커리큘럼으로는 충실**하지만,
현대 코딩 인터뷰의 실제 풀이 도구상자에서 압도적으로 많이 쓰이는 **자료구조 중심 패턴(투 포인터,
슬라이딩 윈도우, 모노토닉 스택, 트라이, 힙, 연결리스트, 순수 이분탐색)이 통째로 빠져 있다.** 이
갭은 "저 26개만 벤치마크하면 실제 인터뷰 대비 신호를 놓친다"는 뜻이지, 26개 자체가 틀렸다는 뜻은
아니다 — 두 세트가 겹치는 부분(BFS/DFS/DP/그리디/정렬)은 여전히 크다.

---

## 한국 코딩테스트에서 달라지는 점

검색 결과는 회사별 공식 통계가 아니라 커뮤니티 후기(velog, 코드트리 블로그 등) 위주였다는 점을
먼저 밝힌다. 아래는 그 후기들에서 일관되게 반복되는 패턴이다.

- **삼성 SW 역량테스트**: 4시간에 2문제(문제당 권장 2시간), 각 10개 테스트케이스. 문제 유형은
  **시뮬레이션·구현·완전탐색·BFS/DFS·DP**에 집중되고, 미국식 화이트보드 인터뷰의 "알고리즘 이름을
  맞히는" 방식이 아니라 **한 문제 안에 여러 조건이 얽힌 조건 분기·예외 처리를 정확히 구현하는
  능력**을 시험한다는 후기가 다수. "2차원 배열에서 4방향/8방향 이동" 같은 구현 디테일이 반복
  강조됨 — 이는 26개 목록에도, 위 갭 목록에도 없는 **"구현력(implementation-heavy) 자체가
  하나의 평가축"**이라는 한국 코딩테스트 특유의 성격이다.
- **완전탐색(브루트포스) 비중**: 프로그래머스 고득점 Kit와 삼성 기출 분석 모두에서 완전탐색을
  DFS/BFS·DP와 대등한 별도 유형으로 취급한다. 미국식 인터뷰 자료(NeetCode 등)에서는 "완전탐색"이
  독립 카테고리로 거의 언급되지 않고 backtracking/brute-force로 뭉뚱그려지는 것과 대조적이다.
- **카카오**: 문자열 파싱·구현·트리·그래프·백트래킹·이분탐색·구간합이 반복 출제 유형으로 언급되며,
  "복잡한 알고리즘 지식보다 요구사항을 정확히 구현하는 능력"이 핵심이라는 평가가 다수. 쉬운
  문제부터 어려운 순서로 배치되는 구조도 특징으로 언급됨.
  ⚠️ **미검증**: 이 부분은 개인 후기(velog) 기반이며 카카오의 공식 출제 기준 문서는 찾지 못했다.
- **네이버/라인/쿠팡**: 검색으로는 회사별 세부 유형 차이를 확인할 만한 신뢰도 있는 자료를 찾지
  못했다. 확인된 사실은 (1) 쿠팡이 국제 플랫폼(Codility류)을 쓰는 경우가 보고된다는 것, (2) 네이버는
  자체 플랫폼을 쓴다는 것 정도이며, 두 회사 모두 국제 표준에 가까운 알고리즘 문제(정렬·탐색·트리
  순회·대규모 데이터 처리)를 출제한다는 두루뭉술한 서술만 확인됐다. **이 항목의 구체적 문제 유형
  비교는 이 조사에서 검증하지 못했다 — 추가 확인 필요.**
- **백준 단계별 풀이 태그 분포**(velog 후기 인용, 실버-골드 추천 문제 수): 그래프 탐색(20-10),
  DP(15-10), 이분탐색(15-10), 다익스트라(15-10), 플로이드워셜(10-6), 유니온파인드(10-6),
  MST(10-6), 투포인터(10-6), 위상정렬, 비트마스킹(10-6). 이 분포는 26개 목록에 없는
  **이분탐색·유니온파인드·투포인터**가 그래프/DP와 대등한 비중으로 취급됨을 보여준다 — 위 갭
  목록과 정확히 일치하는 결과다.

**결론적으로**: 미국식 인터뷰가 "패턴 인식"(어떤 자료구조/기법을 꺼낼지 빠르게 판단)에 가깝다면,
한국 코딩테스트(특히 삼성·카카오)는 "구현 정확도"(조건이 많은 시뮬레이션을 버그 없이 완성하는 것)에
더 가깝다는 것이 여러 소스에 걸쳐 일관되게 나타난 서술이다. 다만 이 대비 자체도 커뮤니티 후기의
정성적 인상을 종합한 것이며, 정량적으로 검증된 통계는 아니다.

---

## 출처 목록

**국제(영문) — LeetCode/인터뷰 준비 생태계:**
- [I completed NeetCode 150, Blind 75, and Grind 75 — Medium](https://medium.com/@codegrey/i-completed-neetcode-150-blind-75-and-grind-75-heres-the-only-list-you-actually-need-fe5cf6e72088)
- [Blind 75 vs NeetCode 150: 800 Interviews Tracked](https://faangcoder.ai/blog/blind-75-vs-neetcode-150)
- [LeetCode 75 vs Blind 75 vs NeetCode 150 (2026 Guide) — InterviewChamp.AI](https://interviewchamp.ai/learn/leetcode-75-vs-blind-75-vs-neetcode-150-2026)
- [NeetCode 150 vs Blind 75 — Codeintuition](https://www.codeintuition.io/blogs/neetcode-150-vs-blind-75)
- [Grind 75 vs LeetCode patterns — Educative](https://www.educative.io/blog/grind-75-vs-leetcode-patterns)
- [Top Interview 150 - Study Plan - LeetCode](https://leetcode.com/studyplan/top-interview-150/)
- [Wrapping up 2025! with the most asked Interview questions — LeetCode Discuss](https://leetcode.com/discuss/post/7417074/)
- [LeetCode Interview Questions: Top Patterns by Company (2026) — InterviewPilot](https://interviewpilot.dev/blog/leetcode-interview-questions)
- [Top 50 DSA Questions for 2025 Interviews — GetSDEReady](https://getsdeready.com/top-50-dsa-questions-for-2025-interviews/)
- [Mastering Data Structures and Algorithms for FAANG Interviews — AlgoMap](https://algomap.io/view-post/mastering-data-structures-and-algorithms-for-faang-interviews-a-comprehensive-guide)
- [Top 10 Graph Algorithms for Coding Interviews — Scale.jobs](https://scale.jobs/blog/top-10-graph-algorithms-for-coding-interviews)
- [Graph Algorithms One Place — LeetCode Discuss](https://leetcode.com/discuss/general-discussion/969327/Graph-Algorithms-One-Place-or-Dijkstra-or-Bellman-Ford-or-Floyd-Warshall-or-Prims-or-Kruskals-or-DSU/)
- [Top 19 Technical Algorithm Interview Questions — Toptal](https://www.toptal.com/algorithms/interview-questions)
- [Should an interviewee be able to write Quicksort/Merge sort on a whiteboard? — Quora](https://www.quora.com/Should-an-interviewee-be-able-to-write-out-the-code-to-Quicksort-and-Merge-sort-in-a-whiteboard-interview)
- [Implement Huffman encoding — Interview Question for Amazon (Taro)](https://www.jointaro.com/interview-insights/amazon/implement-huffman-encoding/)
- [Google Onsite SWE — Huffman Coding Algorithm — LeetCode Discuss](https://leetcode.com/discuss/interview-question/416316/google-onsite-software-engineer-huffman-coding-algorithm/)
- [N-Queens Interview Question for Meta — Taro](https://www.jointaro.com/interview-insights/meta/n-queens/)
- [How to identify and solve topological sort questions — LeetCode Discuss](https://leetcode.com/discuss/interview-question/6136469/How-to-identify-and-solve-topological-sort-questions/)
- [Should I know min-cut-max-flow, Dijkstra, A* by heart? — LeetCode Discuss](https://leetcode.com/discuss/explore/google/403885/should-i-know-how-to-implement-min-cut-max-flow-dijkstras-and-a-by-heart/)
- [Min Cost to Connect All Points — NeetCode](https://neetcode.io/solutions/min-cost-to-connect-all-points)
- [Meeting Rooms II — Hello Interview](https://www.hellointerview.com/community/questions/meeting-rooms-2/cm5eh7nrh04u1838orn6jicpz)
- [Karatsuba algorithm for Google interview? — Quora](https://www.quora.com/Im-preparing-for-interview-for-Google-Do-I-have-to-know-Karatsuba-algorithm-for-fast-multiplication-of-two-integers)
- [Longest Increasing Subsequence — LeetCode](https://leetcode.com/problems/longest-increasing-subsequence/)
- [Fractional Knapsack Problem — GeeksforGeeks](https://www.geeksforgeeks.org/dsa/fractional-knapsack-problem/)

**한국 — 코딩테스트/기업 후기:**
- [코딩테스트 고득점 Kit — 프로그래머스 스쿨](https://school.programmers.co.kr/learn/challenges?tab=algorithm_practice_kit)
- [[코테, 알고리즘] 프로그래머스 고득점 Kit 시리즈 — velog(@kjyeon1101)](https://velog.io/@kjyeon1101/%EC%BD%94%ED%85%8C-%EC%95%8C%EA%B3%A0%EB%A6%AC%EC%A6%98-%ED%94%84%EB%A1%9C%EA%B7%B8%EB%9E%98%EB%A8%B8%EC%8A%A4-%EA%B3%A0%EB%93%9D%EC%A0%90-Kit-DFSBFS-2)
- [3. 백준 유형별로 미는법 — velog(@skiende74)](https://velog.io/@skiende74/%EB%B0%B1%EC%A4%80-%EC%9C%A0%ED%98%95%EB%B3%84%EB%A1%9C-%EB%AF%B8%EB%8A%94%EB%B2%95)
- [최단 경로 단계 — 백준 Step 26](https://www.acmicpc.net/step/26)
- [2025 삼성 SW 역량테스트 기출∙예상 문제 및 준비 팁 — 코드트리 블로그](https://www.codetree.ai/blog/2025-%EC%82%BC%EC%84%B1-sw-%EC%97%AD%EB%9F%89%ED%85%8C%EC%8A%A4%ED%8A%B8-%EA%B8%B0%EC%B6%9C%E2%88%99%EC%98%88%EC%83%81-%EB%AC%B8%EC%A0%9C-%EB%B0%8F-%EB%8B%A8%EA%B8%B0-%EC%A4%80%EB%B9%84-%ED%8C%81/)
- [2025 삼성 공채: SW 역량 테스트 준비 가이드 — 코드트리 블로그](https://www.codetree.ai/blog/2025-%EC%82%BC%EC%84%B1-%EA%B3%B5%EC%B1%84-sw-%EC%97%AD%EB%9F%89-%ED%85%8C%EC%8A%A4%ED%8A%B8-%EC%A4%80%EB%B9%84-%EA%B0%80%EC%9D%B4%EB%93%9C/)
- [삼성 SW 역량테스트 문제 리스트 — PROJECT REBAS](https://rebas.kr/789)
- [코딩테스트 문제 유형 정리 — velog(@pppp0722)](https://velog.io/@pppp0722/%EC%BD%94%EB%94%A9%ED%85%8C%EC%8A%A4%ED%8A%B8-%EB%AC%B8%EC%A0%9C-%EC%9C%A0%ED%98%95-%EC%A0%95%EB%A6%AC)
- [[후기] 2026 카카오 신입공채 코딩 테스트 후기 — velog(@pcjo1202)](https://velog.io/@pcjo1202/%ED%9B%84%EA%B8%B0-2026-%EC%B9%B4%EC%B9%B4%EC%98%A4-%EC%8B%A0%EC%9E%85%EA%B3%B5%EC%B1%84-%EC%BD%94%EB%94%A9-%ED%85%8C%EC%8A%A4%ED%8A%B8-%ED%9B%84%EA%B8%B0)
- [회사별 코딩테스트 스타일 및 후기 — velog(@soonyoung)](https://velog.io/@soonyoung/%ED%9A%8C%EC%82%AC%EB%B3%84-%EC%BD%94%EB%94%A9%ED%85%8C%EC%8A%A4%ED%8A%B8-%EC%8A%A4%ED%83%80%EC%9D%BC-%EB%B0%8F-%ED%9B%84%EA%B8%B0)
- [네카라쿠배 코딩테스트 준비, 이것만은 꼭! — 코드트리 블로그](https://www.codetree.ai/blog/%EB%84%A4%EC%B9%B4%EB%9D%BC%EC%BF%A0%EB%B0%B0-%EC%BD%94%EB%94%A9%ED%85%8C%EC%8A%A4%ED%8A%B8-%EC%A4%80%EB%B9%84-%EC%9D%B4%EA%B2%83%EB%A7%8C%EC%9D%80-%EA%BC%AD/)
- [2025 코딩테스트 준비법 — 링커리어 커뮤니티](https://community.linkareer.com/employment_data/4218903)

**미검증/일화적으로 표시한 주장**:
1. "그래프 30%, 트리 25%, DP 20%"(Reddit 100+ FAANG 인터뷰 자체 집계) — 원문 Reddit 게시물을
   직접 확인하지 못했고 2차 인용(WebSearch 요약)만 확보. 통계적 방법론 불명.
2. 카카오/네이버/라인/쿠팡의 세부 유형 비교는 개인 후기(velog) 기반이며 회사 공식 발표가 아니다.
3. 프로그래머스 고득점 Kit이 "테스트에 자주 나오는 유형"을 반영해 만들어졌다는 설명 자체는
   프로그래머스 공식 소개 문구이나, 그 뒤에 깔린 실제 빈도 데이터(어느 기업이 얼마나 냈는지)는
   공개되어 있지 않다.
