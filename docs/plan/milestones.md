---
title: Matum 项目里程碑记录
doc_id: MILESTONES
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-31
source_of_truth: false
---

# Matum 项目里程碑记录

本文件只记录项目演进中**真正值得纪念的关键里程碑**（突破内容、证据链接与阶段复盘评价）。

- **规划与门禁**：见 [roadmap.md](./roadmap.md)
- **当前实测快照**：见 [status.md](./status.md)
- **日常实测流水归档**：见 [development-log.md](./development-log.md)

---

## 2026-12-31 — 迈出 Reproducible Builds 与全源码可信自举第一步（ADR-0070 S1）

- **关联决策**：[ADR-0070](../adr/0070-full-source-bootstrap-strategy.md)（路线 A：`stage0-posix` / `TinyCC`）
- **实测依据**：`.ai/task-cards/TC-0288-adr0070-tinycc-s1-probe.md`、[development-log.md](./development-log.md)
- **关键突破**：
  1. 在 Linux x86-64（Ubuntu 26.04.1 LTS）上，使用 TinyCC `0.9.28rc` 零修改编译并链接 `matum` C11 stage0（`src/` 全部 **33/33** 个源文件通过，零报错、零告警）。
  2. 搭配 `tatum` / `tatum-link` 跑通 L2 12 模块三阶段自举固定点（`l2_stage2 == l2_stage3`）。
  3. **GCC 15.2 与 TinyCC 0.9.28rc 双宿主交叉验证**：两种不同 C 编译器最终自举出的 `l2_stage2` ELF64 二进制 SHA256 逐字节一致（`75e0bb401010882176adc879e80cd70291d4900bac3b230228735896ea6f30f4`）。
- **里程碑评价**（`funnyddq`，2026-12-31）：
  > 这是项目演进中的一个重要里程碑：我们正式迈出对接 Reproducible Builds（可复现构建）与全源码可信自举的第一步。在实际验证中，`matum` 的 C11 前端零修改即通过 TinyCC `0.9.28rc` 编译（零报错、零告警），且经 TinyCC 与 GCC 双宿主自举出的 L2 产物实现逐字节一致，充分印证了项目工程实践的稳健与高效。
- **后续方向**：待 `tatum` 仓完成 TinyCC 编译兼容性探针后，推进 ADR-0070 S2（全链路 `tcc` 版 `tatum` + `tatum-link` + `matumc` 闭环）。
