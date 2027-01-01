---
title: Matum 提示音协议
doc_id: NOTIFY
version: 0.4
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# 提示音协议（Notification Cue）

本文件规定"什么时候必须发信号、发哪一种、失败怎么办"。提示音是**协作信号**，不是验收依据。

## 1. 触发时机（必须播放）

| # | 时机 | 类型 |
| --- | --- | --- |
| N-1 | 任务卡完成且 `verify.py` 通过 | `done` |
| N-2 | 需要用户确认/澄清/批准（任务卡、ADR、基线、Gate） | `attention` |
| N-3 | 因阻塞、缺权限、发现文档冲突而停止实现 | `attention` |
| N-4 | Gate 通过或一票否决 | `done` / `fail` |
| N-5 | 校验失败导致无法收口 | `fail` |
| N-6 | N-1 与 N-2 同轮成立 | **先 `done` 后 `attention`** |

**每轮回复用户前的最后一个动作**必须是播放对应提示音。纯问答（未改动任何文件）不强制。

## 2. 三种信号

| 类型 | 旋律 | 语义 |
| --- | --- | --- |
| `done` | 上行二音（880 → 1174 Hz） | 已完成，可以离开 |
| `attention` | 下行三音（660 → 523 → 440 Hz） | 已停下，等你回答 |
| `fail` | 低沉二音（330 → 220 Hz） | 校验/门禁失败，需处理 |

合成逻辑在 `tools/notify.py`（Python 标准库写 WAV），`--dry-run` 只校验参数不播放。

## 3. 执行方式

```powershell
python tools/notify.py --type done
python tools/notify.py --type done ; python tools/notify.py --type attention
python tools/notify.py --type done --dry-run     # CI/无人值守
```

- `--strict` 才让播放失败返回非零；默认失败也返回 0。
- 播放是即时协作信号，**不要**把播放记录写入任务卡、交接记录或其他文件。

## 4. 平台与降级

| 平台 | 播放器 | 降级 |
| --- | --- | --- |
| Windows | PowerShell `System.Media.SoundPlayer.PlaySync()` | 终端 BEL `\x07` + 一行说明 |
| macOS | `afplay` | 同上 |
| Linux | `aplay -q` | 同上 |
| 无音频设备/超时 | — | BEL + 说明，退出码仍为 0 |

临时 WAV 写在系统临时目录，播放后删除；不写入仓库、不上传数据。静音环境不可闻属已知限制，仍须按 §1 调用。

## 5. 禁止事项

- 不得因播放失败中断任务、阻止提交或改变 DoD 结论。
- 不得用提示音代替文字结论；最终回复仍须完整复述结果、改动与待决事项。
- 不得跳过 N-2：系统"停下等待交互"却没有任何信号，视为本轮流程未完成。
