| N | Power cut just before | APPEND: recovered, replay | CREATE: recovered, replay | Once? |
|---:|---|---|---|---|
| 1 | `log_write` call #1 | 0, `r=6 count=1` | 0, `r=0 exists=1` | yes |
| 2 | `log_write` call #2 | 0, `r=6 count=1` | 0, `r=0 exists=1` | yes |
| 3 | `log_write` call #3 | 0, `r=6 count=1` | 0, `r=0 exists=1` | yes |
| 4 | `log_write` call #4 | 0, `r=6 count=1` | 0, `r=0 exists=1` | yes |
| 5 | `log_write` call #5 | 0, `r=6 count=1` | 0, `r=0 exists=1` | yes |
| 6 | log-block write #1 | 0, `r=6 count=1` | 0, `r=0 exists=1` | yes |
| 7 | log-block write #2 | 0, `r=6 count=1` | 0, `r=0 exists=1` | yes |
| 8 | log-block write #3 | 0, `r=6 count=1` | 0, `r=0 exists=1` | yes |
| 9 | log-block write #4 | 0, `r=6 count=1` | 0, `r=0 exists=1` | yes |
| 10 | **COMMIT header** write | 0, `r=6 count=1` | 0, `r=0 exists=1` | yes |
| 11 | home-block write #1 | 4, `r=6 count=1` | 4, `r=0 exists=1` | yes |
| 12 | home-block write #2 | 4, `r=6 count=1` | 4, `r=0 exists=1` | yes |
| 13 | home-block write #3 | 4, `r=6 count=1` | 4, `r=0 exists=1` | yes |
| 14 | home-block write #4 | 4, `r=6 count=1` | 4, `r=0 exists=1` | yes |
| 15 | CLEAR header write | 4, `r=6 count=1` | 4, `r=0 exists=1` | yes |
| 16 | return to user (reply lost) | 0, `r=6 count=1` | 0, `r=0 exists=1` | yes |

16/16 APPEND and 16/16 CREATE points: exactly once. `NOCRASH` at N=17 (APPEND) and N=17 (CREATE), so no point was skipped. Logs: `crashlogs/append/`, `crashlogs/create/`.
