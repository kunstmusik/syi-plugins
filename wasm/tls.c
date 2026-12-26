/* SPDX-License-Identifier: Apache-2.0 */
/* With no TLS objects, wasm-ld 21 emits __tls_align = 0. The 7.0.0
   shared host requires a power of two even for a zero-length TLS block.
   Give the linker an actual per-thread object in each side module. */
static _Thread_local unsigned int tls_anchor __attribute__((used, retain));
