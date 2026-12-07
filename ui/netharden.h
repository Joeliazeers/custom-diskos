/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* netharden.h - close what the stock system leaves open on Wi-Fi: two services nothing uses, and the Wi-Fi password files
 * readable by every account. rpcbind and rpc.statd are left alone: the stock player mounts NFS shares and needs them. */
#ifndef NETHARDEN_H
#define NETHARDEN_H

typedef int (*netharden_kill_fn)(int pid);

/* Signals (through kill_fn) every "dnsmasq" process, and every "rpc.mountd" process unless the exports file lists a share.
 * proc_dir is /proc. Returns how many were signalled. */
int netharden_services(const char *proc_dir, const char *exports_path, netharden_kill_fn kill_fn);

/* Makes each regular file owner-only (0600) when group or others have any access. Links and missing files are skipped.
 * Returns how many files changed. */
int netharden_files(const char *const *paths, int n);

#endif
