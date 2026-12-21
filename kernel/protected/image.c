/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

#include <string.h>

#include "../reloc.h"

/* A protected program's image (spec/abi/kernel-v16.md#programs) and the stubs it calls. The
 * program object is placed in private frames owned by its task, with .data starting on a page,
 * linked for its virtual address and mapped: .text executable and read-only, .data and .bss
 * writable and not executable. An undefined name resolves only to the slot of the kernel export
 * of that name, never to a kernel address. */

#define SLOT_HEADER 0x0EFE0043u /* NOP, then a long JMP to the next word, as a kernel shim */
#define STUB_LIT 0x01FE0043u    /* NOP, then a long LIT of the next word */
#define STUB_CALL 0x00110052u   /* SYSCALL, RET: the result word is the call's result */
#define STUB_CALL_VOID 0x00030052u /* SYSCALL, DROP: a void export leaves no word */
#define STUB_RET_VOID 0x00430011u  /* RET, NOP */
#define STUB_PAD 0x00430043u       /* NOP, NOP */

/* The slot of the export whose function is export, or 0. */
uint32_t protected_slot_of(const void *export)
{
    uint32_t i;

    for (i = 0; i < kernel_export_count; i++) {
        if (kernel_exports[i].target == export) {
            return PVA_SLOTS + i * SHIM_SIZE;
        }
    }
    return 0;
}

/* Fills the slot page and the stub page. Slot i, for a service number below PSERVICES, jumps to
 * stub i, which pushes i and executes SYSCALL. The remaining slots hold HALT, which ends a user
 * task that reaches one. */
void protected_stubs_build(uint32_t *slots, uint32_t *stubs)
{
    uint32_t i;

    memset(slots, 0, PAGE_SIZE);
    /* A void thread entry returns to LIT 0 then a long JMP to TaskExit. */
    slots[PSERVICES * 2u] = 0x0EFE0001u;
    slots[PSERVICES * 2u + 1u] = protected_slot_of(&TaskExit);
    for (i = 0; i < PSERVICES; i++) {
        const PService *service = i < kernel_export_count ? protected_service(i) : NULL;
        bool is_void = service != NULL && service->is_void;
        uint32_t *stub = stubs + 4u * i;

        slots[2u * i] = SLOT_HEADER;
        slots[2u * i + 1u] = PVA_STUBS + 16u * i;
        stub[0] = STUB_LIT;
        stub[1] = i;
        stub[2] = is_void ? STUB_CALL_VOID : STUB_CALL;
        stub[3] = is_void ? STUB_RET_VOID : STUB_PAD;
    }
}

/* Resolves an undefined name to its export's slot, or 0 for a name the kernel does not export. */
static uint32_t resolve_slot(const char *name, void *ctx)
{
    uint32_t i;

    (void)ctx;
    for (i = 0; i < kernel_export_count; i++) {
        if (strcmp(kernel_exports[i].name, name) == 0) {
            return PVA_SLOTS + i * SHIM_SIZE;
        }
    }
    return 0;
}

static uint32_t pages_for(uint32_t bytes)
{
    return bytes == 0 ? 1u : (bytes - 1u) / PAGE_SIZE + 1u;
}

/* The program's entry, __cc_entry, once reloc_resolve has given it its final address. */
static uint32_t entry_of(const ElfObject *object)
{
    ElfSymbol symbol;
    uint32_t i;

    for (i = object->first_global; i < object->symbol_count; i++) {
        elf_symbol(object, i, &symbol);
        if (symbol.section == ELF_TEXT && strcmp(symbol.name, "__cc_entry") == 0) {
            return symbol.value;
        }
    }
    return 0;
}

/* Relocate the initialized bytes into a private backing run. No user
 * mapping exists yet. Full BSS pages need no backing storage. */
int32_t protected_place(PProcess *process, ElfObject *object, uint32_t *entry)
{
    uint32_t image;
    uint32_t pages;
    uint32_t block;
    const char *missing;

    object->text_align = PAGE_SIZE;
    image = reloc_image_size(object);
    if (image == 0 || image > 0x30000000u - PVA_BIG_IMAGE) {
        return KERR_NO_SPACE;
    }
    process->image = image <= PVA_PARAMS - PVA_IMAGE ? PVA_IMAGE : PVA_BIG_IMAGE;
    process->text_bytes = object->length[ELF_TEXT];
    process->image_end = process->image + pages_for(image) * PAGE_SIZE;
    process->data = reloc_section_base(object, process->image, ELF_DATA);
    process->initialized = reloc_section_base(object, 0, ELF_BSS);
    pages = pages_for(process->initialized);
    block = PagesTake(pages);
    if (block == 0) {
        return KERR_NO_SPACE;
    }
    memset((void *)block, 0, pages * PAGE_SIZE);
    process->backing = block;
    object->length[ELF_BSS] = 0; /* reloc_place must not clear uncommitted pages */
    reloc_place(object, block);
    missing = reloc_resolve(object, process->image, &resolve_slot, NULL);
    if (missing != NULL) {
        console_print("protected: unresolved symbol %s\n", missing);
        return KERR_UNRESOLVED;
    }
    reloc_apply(object, block);
    *entry = entry_of(object);
    if (*entry < process->image || *entry >= process->data) {
        return KERR_NOT_PROGRAM;
    }
    return 0;
}

/* Embedded test images have not passed through the file loader. */
static int32_t parse_private(PProcess *process, uint8_t *file, uint32_t bytes, uint32_t *entry)
{
    ElfObject parsed;
    int32_t result = elf_parse(file, bytes, &parsed, file + bytes, elf_scratch_bytes(bytes));

    return result == 0 ? protected_place(process, &parsed, entry) : result;
}

/* Loads the program object of bytes bytes at object into process, whose task is the caller. The
 * object is copied into a scratch run first, since linking writes final addresses into it, so the
 * same object can start any number of processes. */
int32_t protected_load(PProcess *process, const uint32_t *object, uint32_t bytes, uint32_t *entry)
{
    uint32_t scratch = elf_scratch_bytes(bytes);
    uint32_t file;
    int32_t result;

    if (bytes == 0 || scratch > UINT32_MAX - bytes - PAGE_SIZE) {
        return KERR_INVALID;
    }
    file = PagesTake(pages_for(bytes + scratch));
    if (file == 0) {
        return KERR_NO_SPACE;
    }
    memcpy((void *)file, object, bytes);
    result = parse_private(process, (uint8_t *)file, bytes, entry);
    PagesGive(file);
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
