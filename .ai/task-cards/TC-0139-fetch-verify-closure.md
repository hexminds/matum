---
card_id: TC-0139
title: --fetch 与 --verify-lock 依赖闭包
level: L2
status: Confirmed
owner: funnyddq
created: 2026-12-25
related_fr: [FR-29]
related_adr: [ADR-0043, ADR-0042, ADR-0019, ADR-0020]
related_task: [T-16, TC-0138]
---

# TC-0139 获取与锁校验闭包

## 目标

按 ADR-0043 D1–D8 对闭包执行获取和锁集合校验。保持无清单叶子输出兼容，
不写锁文件，不改变自举前端。复用既有逐层求解及获取校验逻辑。

## 上下文与边界

依据 docs/01-charter.md、docs/03-requirements.md、docs/06-low-level-design.md、
ADR-0043、ADR-0042、ADR-0019、ADR-0020 和 TC-0138。
仅处理 C 编译驱动层；禁止锁写入、回溯求解、第三方依赖、自举及后端改动。

## 文件白名单

- src/depclosure.c、src/depclosure.h、src/fetch.c、src/fetch.h、src/depverify.c、src/depverify.h、src/main.c
- tests/fetch/**、tests/depverify/**、tests/resolve/**（新增夹具与用例，保留原断言）
- docs/06-low-level-design.md、docs/07-traceability.md、docs/09-operations.md
- docs/plan/roadmap.md、docs/plan/status.md、docs/plan/risks.md
- docs/adr/0043-dependency-tree-recursion.md（实现进度）
- .ai/task-cards/TC-0139-fetch-verify-closure.md、.ai/sessions/**、.ai/bug-log.md

## 验收

- 多层 path 与 registry 获取按声明序输出，缓存幂等，锁与源文件不变。
- 锁校验覆盖传递缺项、额外项、版本冲突、重复来源和有效闭包。
- 环、身份冲突与来源冲突沿用 ADR-0043 诊断。
- 原有 fetch、depverify、resolve、registry、git 套件保持通过。
- 完成后运行 verify.ps1，记录实际输出与剩余风险。

## 基线

setup_env.ps1 后运行 test.ps1 -Category fetch -NoReport（10/10）及
test.ps1 -Category depverify -NoReport（11/11），退出码均为 0。


## 实施与验证

- 获取复用逐层求解与既有获取分支，缓存归根项目。锁校验读取已有清单，不获取或写锁。
- 新增有向边检测，覆盖多个根依赖之间形成的环。
- `test.ps1 -Category fetch -NoReport` 与 `depverify` 定向测试通过。
- 设置 Tatum release/bin 到 PATH 后，`.\verify.ps1` 输出 581/581、VERIFY OK，退出码 0。
- `.\bootstrap.ps1 -NoClean -Mode all` 退出码 0，L1/L2 固定点一致。
- 新增闭包测试跳过 L2 自举编译器，因闭包属于 C11 驱动层。
