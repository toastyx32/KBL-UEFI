# QHEE / EL2 compliance

How KBL stays alive under the A52s hypervisor. This is the research record for the
kernel-handoff step.

## Boot stack on a52sxq

```
PBL (EL3 secure) → XBL (EL3 secure setup) → QHEE (EL2) → ABL (EL1) → KBL UEFI (EL1) → Android (EL1)
```

QHEE is Qualcomm's hypervisor execution environment. It is loaded and verified by XBL
and runs at EL2 under TZ authority. It initializes itself, then drops to EL1 into ABL.
The same EL1 context is inherited by KBL and by the Android kernel.

Evidence on this device:

- `hyp` GPT partition (verified by XBL).
- Vendor DTB: `reserved-memory/hyp@80000000` (6 MiB, `no-map`), `HYP_CMA` ion heap,
  `qcom,hyplog-enabled`, `qcom,hyp-core-ctl`.
- Vendor kernel: `CONFIG_QCOM_HYP_CORE_CTL=y`, `drivers/soc/qcom/hyp_core_ctl.c`
  (reserves CPUs for the hypervisor through HAVEN hcalls), `drivers/soc/qcom/hab/hyp_stub.c`.
- `CONFIG_HAVEN_DRIVERS`, `CONFIG_QRTR_HAVEN`, `CONFIG_HVC_HAVEN` are enabled in the
  vendor defconfig. HAVEN is the old name of Qualcomm's Gunyah guest interface, but
  this is generic Qualcomm configuration and **not** proof that the device runs
  Gunyah. The user confirmed QHEE; a runtime check (`/sys/hypervisor`, dmesg) is
  still on the device checklist.
- Samsung Knox components may also sit at EL2. The bootloader is unlocked and the
  Knox efuse is tripped, but KBL never assumes they are inactive.

## What QHEE owns (off limits from EL1)

| Resource | Why |
|---|---|
| EL2 system registers (`HCR_EL2`, `SCTLR_EL2`, `CPTR_EL2`, `VTTBR_EL2`, `ICH_*`, ...) | inaccessible/trapped at EL1 |
| Stage-2 translation | all EL1 physical accesses are IPA→PA through it |
| Timer virtualization (`CNTHCTL_EL2`, `CNTVOFF_EL2`, `CNTFRQ`) | EL1 cannot set the frequency |
| GIC virtualization (`ICH_*`, virtual CPU interface) | EL1 sees only its own interface |
| PSCI conduit (SMC or HVC) | defined by the device tree and QHEE |
| CPU power state / vCPU mapping | `hyp_core_ctl` reserves CPUs for the hypervisor |
| Hyp memory, logs | `no-map` reserved region, HYP_CMA |

## Binding rules for KBL

1. **EL1 only.** Read `CurrentEL` and record it. On the A52s it must be EL1. Do not
   copy Renegade/edk2-msm EL2 setup paths; they apply to devices where ABL leaves EL2
   accessible, not to a QHEE device.
2. **No `HVC`/`SMC`.** KBL makes no PSCI calls and no secure-monitor calls.
3. **Never write** the `hyp` partition, hyp reserved memory or HYP_CMA.
4. **Single core.** No MP services, no CPU hotplug, no `CPU_ON`/`CPU_OFF`.
5. **Preserve timer/GIC state** or quiesce exactly the way ABL does before kernel entry.
6. **Reuse ABL's handoff** (`PreparePlatformHardware`, then jump with `x0 = DTB`),
   rather than inventing a new sequence.
7. **Use the ABL-provided DTB.** It already carries the memory map, PSCI node, timer,
   reserved-memory and the initrd range.
8. **Stay inside stage-2 mapped memory.** Reuse the regions ABL used for the kernel and
   ramdisk; do not allocate arbitrary high memory for the next kernel.
9. Exit boot services, mask DAIF, disable MMU/D-cache, clean to PoC, then jump.
10. No UEFI runtime services for the Android kernel.

## Why kernel init can crash under QHEE

Linux's early arm64 init writes a large number of EL1 registers and expects the EL2
configuration left by the bootloader. Things that can go wrong:

- **Trap bits in `HCR_EL2`.** QHEE may trap accesses to EL1 registers (TGE/TVM/TTLB/
  TPU/TPC/TSW/TACR/TID*/TWE/TSC/...). If KBL changes EL1 state that ABL normally sets,
  the kernel's first write can fault into QHEE.
- **GIC state.** If the distributor/redistributor are left enabled or partially
  configured differently from ABL's handoff, Linux's GIC init can hang or fault.
- **Timers.** A wrong `CNTVOFF`/`CNTFRQ` or a timer left enabled can hang early boot.
- **PSCI.** Clobbered CPU state or a wrong conduit (`hvc` vs `smc` in the DTB) breaks
  secondary CPU bring-up.
- **Memory.** Using memory outside QHEE's stage-2 map gives an immediate stage-2 fault;
  touching hyp memory can kill the hypervisor (and the device).
- **Secondary cores.** Bringing them up or parking them differently than ABL did can
  confuse QHEE's vCPU management.
- **UEFI leftovers.** Leaving the GIC/timer in a UEFI-specific state, or returning to
  UEFI runtime after `ExitBootServices`, is undefined.

## Verification plan

1. **QEMU first** (this repo): validate the arm64 Image header, `CurrentEL`, memory
   placement and DTB edits against a test kernel. QEMU has no QHEE, so it proves the
   Linux protocol, not hypervisor compliance.
2. **Register-state diff on device**: a tiny payload that dumps EL1-visible state
   (`CurrentEL`, `SCTLR_EL1`, `TCR_EL1`, `TTBR0/1_EL1`, `MAIR_EL1`, `CNTFRQ_EL0`,
   `CNTVCT_EL0`, `CNTPCT_EL0`, `MPIDR_EL1`, `MIDR_EL1`, `DAIF`, GICR state) when booted
   by stock ABL versus by KBL. Diff the two dumps; any difference is a bug to explain.
3. **Minimal test kernel** with `earlycon` before any Android kernel.
4. **Serial log capture** at every step; keep the stock boot image for rollback.
5. If QHEE traps something, the exception information may be visible in the hypervisor
   log (`hyplog` region / `logfs` partition). Treat that as diagnostic only; never
   write it from KBL.

## Sources

- QHEE boot flow and EL drop: <https://jaseg.de/blog/kvm-on-qualcomm-arduino-uno-q>
- Qualcomm Linux boot architecture: <https://docs.qualcomm.com/bundle/publicresource/topics/80-70017-4/architecture.html>
- ABL/LinuxLoader analysis: <https://0wn.kr/blog/2024/05/15/android-bootloader-analysis-2/>
- arm64 boot protocol (EL1/EL2 requirements): <https://www.kernel.org/doc/html/latest/arch/arm64/booting.html>
- Qualcomm Secure Launch overview: <https://github.com/TravMurav/Qcom-Secure-Launch>
- Samsung RKP at EL2: <https://blog.impalabs.com/2111_attacking-samsung-rkp.html>
- Samsung H-Arx hypervisor: <https://dayzerosec.com/blog/2025/03/08/reversing-samsungs-h-arx-hypervisor-part-1.html>
- Hypervisor necromancy (Samsung EL2): <https://phrack.org/issues/70/hypervisor-necromancy-reanimating-kernel-protectors>
