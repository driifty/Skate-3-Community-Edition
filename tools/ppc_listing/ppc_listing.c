/* Disassemble an address range of the mapped TU3 image into the plain listing format that
 * tools/listing_transcriber/transcribe.py reads ("XXXXXXXX  mnemonic operands").
 *
 * Usage: skate3_ppc_listing mapped.bin base start end
 *
 * Decoding uses ReXGlue's binutils-derived PowerPC/VMX128 disassembler (thirdparty/disasm),
 * built from a pinned external source directory; it is not part of this repository.
 * The option bits select PPC64, Altivec, VMX128 and the Xenon extensions, the same set the
 * original private listings were produced with.
 */
#include <dis-asm.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char** argv) {
    if (argc != 5) { fprintf(stderr, "Usage: skate3_ppc_listing mapped.bin base start end\n"); return 2; }
    const uint64_t base = strtoull(argv[2], NULL, 16);
    const uint64_t start = strtoull(argv[3], NULL, 16);
    const uint64_t end = strtoull(argv[4], NULL, 16);
    if (start < base || end <= start || (start & 3) || (end & 3)) { fprintf(stderr, "bad range\n"); return 2; }
    FILE* file = fopen(argv[1], "rb");
    if (!file) { perror(argv[1]); return 1; }
    if (fseek(file, 0, SEEK_END)) return 1;
    const long size = ftell(file);
    if (size <= 0 || end - base > (uint64_t)size) { fprintf(stderr, "range outside image\n"); return 1; }
    rewind(file);
    unsigned char* data = malloc((size_t)size);
    if (!data || fread(data, 1, (size_t)size, file) != (size_t)size) return 1;
    fclose(file);
    disassemble_info info;
    INIT_DISASSEMBLE_INFO(info, stdout, fprintf);
    info.arch = bfd_arch_powerpc;
    info.endian = BFD_ENDIAN_BIG;
    info.private_data = (void*)(uintptr_t)(0x1 | 0x4 | 0x4000 | 0x8000000 | 0x200 | 0x1000000 | 0x10000);
    info.buffer = data;
    info.buffer_vma = base;
    info.buffer_length = (unsigned int)size;
    for (uint64_t at = start; at < end; at += 4) {
        printf("%08llX  ", (unsigned long long)at);
        if (print_insn_ppc(at, &info) != 4) return 1;
        putchar('\n');
    }
    free(data);
    return 0;
}
