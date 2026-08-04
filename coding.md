# Competitive Programming Tracker

> Personal log of solved problems, approaches, and key learnings.

---

## Table of Contents

- [Atcoder](#atcoder)
- [Leetcode](#leetcode)
- [CSES](#cses)
- [Codeforces](#codeforces)
- [Learnings](#learnings)


---

## Atcoder 

| Problem | Approach / Notes |
|---------|-----------------|
| [Water Tanks](https://atcoder.jp/contests/abc359/tasks/abc359_e) | Use of pge and dp to store time of pge |
| [(subset sum = K) with Add and Erase](https://atcoder.jp/contests/abc321/tasks/abc321_f) | subset sum=K using 1D dp; can easily maintain add dp[t]=(dp[t]+dp[t-x]) & delete dp[t]=(dp[t]-dp[t-x]) IMP(add g[s]=f[s]+f[s−x]  delete f[s]=g[s]−f[s−x] use this to determine backward or forward iteration f(old) g(new))|
| [Count Arithmetic Subsequences](https://atcoder.jp/contests/abc362/tasks/abc362_e) | use dp[i][j][len] and iterate i from backward as we require future smaller length for computing current larger length ; O(n^4) solution |
---

## Leetcode

| Problem | Approach / Notes |
|---------|-----------------|
| [2290](https://leetcode.com/problems/minimum-obstacle-removal-to-reach-corner/description/) | 0-1 bfs using deque put smaller at front and larger at back(avoid sorting like dijkstra) |
| [930](https://leetcode.com/problems/binary-subarrays-with-sum/description/) | Prefix sum and map; more 
optimized solution using sliding window/2 ptr |
| [332](https://leetcode.com/problems/reconstruct-itinerary/) | Using dfs and pushing values after dfs call then reverse the ans array |
---

## CSES

| Problem | Approach / Notes |
|---------|-----------------|
| [Advertisement](https://cses.fi/problemset/task/1142/) | Maximal rectangle using pse and nse |
| [Book Shop](https://cses.fi/problemset/task/1158/) | dp[i][x]=max(dp[i+1][x],page[i]+dp[i+1][x-price[i]]) ; need to optimze to 1D dp[x]=max(dp[x],page[i]+dp[x-price[i]]) |
| [Money Sums](https://cses.fi/problemset/task/1745) | if(x+v[i]<=sum && dp[x])dp[x+v[i]]=1; |
| [Two Sets II](https://cses.fi/problemset/task/1093/) | subset sum=k ; reverse iterationf for 1D dp to avoid overcounting; can do forward iteration if used 2D dp;  inverse modulo 2=(ans*500000004)%P |
---

## Codeforces

| Problem | Rating | Approach / Notes |
|---------|--------|-----------------|
| [B. Mike and Feet](https://codeforces.com/contest/547/problem/B) | - | Contribution of each element to a window; efficient updates on smaller windows containing that ele using ans[len]=max(ans[len],ans[len+1]) |

---

## Learnings

### Dynamic Programming

1. *Add DP patterns, tricks, and observations here.*

### Graphs & Trees

1. *Add graph/tree insights here (Dijkstra variants, DFS tricks, rerooting DP, etc.)*

### Strings

1. *Add string algorithm notes here (KMP, Z-function, Manacher, etc.)*

### Greedy & Intervals

1. *Add greedy insights and interval tricks here.*

### Bitmasks & XOR

1. *Add bitmask/XOR tricks here.*

### Math & Number Theory

1. *Add math insights here (sieve, GCD, modular arithmetic, etc.)*

### Implementation Tips

1. *Add C++/language-specific tricks and pitfalls here.*

---

*Last updated: <!-- update this as you go -->*