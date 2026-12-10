# 在现代 QEMU 上运行 xv6-manhattan：问题与修复

本分支（`fix/qemu-compat-and-robustness`）让这套 2021 年的课程内核在
**QEMU 8.x + OpenSBI v1.3 + GCC 13** 的现代环境里完整跑起来：启动到
交互 shell，`ls` / `echo` 等命令正常。上游代码在 QEMU 8.x 上**一启动
就会静默卡死**。

验证环境：Ubuntu（qemu-system-riscv64 8.2.2、gcc 13.2.0）。

## 怎么跑

```bash
make all                          # 编译内核
make user                         # 编译用户程序
make fs                           # 制作根文件系统镜像（需要 sudo 挂载）
make run                          # 启动，退出：Ctrl+A 然后 X
```

工具链默认是 `riscv64-linux-gnu-`；如果你装的是
`riscv64-unknown-elf-`，在命令后加 `TOOLPREFIX=riscv64-unknown-elf-` 即可。

没有 sudo 时可以用 mtools 制作镜像：

```bash
dd if=/dev/zero of=fs.img bs=512k count=512
mkfs.vfat -F 32 -s 4 fs.img
mmd -i fs.img ::/bin
for f in xv6-user/_*; do mcopy -i fs.img "$f" "::/bin/$(basename ${f#_})"; done
mcopy -i fs.img xv6-user/_init ::/init
mcopy -i fs.img xv6-user/_sh   ::/sh
mcopy -i fs.img xv6-user/shrc  ::/shrc
mcopy -i fs.img xv6-user/_echo ::/echo
```

## 8 个修复（按提交顺序）

| 提交 | 问题 | 修复 |
|------|------|------|
| `build(make)` | `-MD` 生成的 `.d` 依赖文件从未被 include，改头文件不重编；链接脚本不在依赖里 | include `.d`、补依赖、链接只传 `$(OBJ)` |
| `fix(hal)` | `readtime()` 裸读 `CLINT_MTIME`；OpenSBI 用 PMP 禁止 S 模式访问 CLINT，一读就 fault | QEMU 下改用 `rdtime` 指令 |
| `fix(console)` | qemu 16550 的接收中断（IER）从未初始化，键盘输入全死 | `consoleinit()` 里使能 RX 中断（此时 MMU 未开，用物理地址） |
| `fix(proc)` | `exit()` 对 `p->cwd`/`p->elf` 无空指针防护，exec 失败即内核 panic，掩盖真实错误 | 加 NULL 判断 |
| `feat(qemu)` | psicasbi (2021) 在 QEMU≥8 直接 panic；`set_next_timeout` 依赖 psicasbi 私有 SBI 调用（OpenSBI 下返回垃圾值→定时器中断风暴）；`page_ref_table` 按 6MB 内存写死 | `-bios default` 用 OpenSBI、内核挪到 `0x80200000`（新增 `linker/qemu.ld`）、超时改用 `readtime()+sbi_set_timer`、引用表按 `PHYSTOP` 推导 |
| `fix(sh)` | `runcmd` 缺 `noreturn` 属性，GCC 13 的 `-Winfinite-recursion` 被 `-Werror` 拦成编译错误 | 加 `__attribute__((noreturn))` |
| `fix(fs)` | `lookup_path` 不会跳过 `.` 分量，而 FAT32 根目录没有 `.` 目录项，`./init` 必然查不到 | 按 POSIX 语义跳过 `.` |
| `fix(fat32)` | 名字匹配用大小写敏感的 `strncmp`，磁盘上 8.3 短名存大写 `INIT`，查 `init` 必败 | FAT 语义本就大小写不敏感，改为不敏感匹配 |

## 设计说明（排坑时的发现）

- 根文件系统是 ramfs（`/dev`、`/proc`…）+ FAT32 挂载在 `/home`；
  第一个进程的 cwd 就是 `/home`，initcode 执行的是 `./init`
- `sbi_xv6_get_timer` 是 psicasbi 私有扩展，任何想脱离 psicasbi 的
  移植（比如用 OpenSBI）都会踩到它
- 烤进 `proc.c` 的 `initcode[]` 数组不会随 `initcode.S` 自动更新，
  改了源码要重新生成数组（`make xv6-user/initcode` + 转成 C 数组）
