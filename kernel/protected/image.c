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

/* Maps the placed image at block: the pages of .text read-only and executable, the rest
 * writable. */
static void map_image(PProcess *process, const ElfObject *object, uint32_t block, uint32_t pages)
{
    uint32_t text_pages = (reloc_section_base(object, 0, ELF_DATA)) / PAGE_SIZE;
    uint32_t i;

    for (i = 0; i < pages; i++) {
        uint32_t flags = i < text_pages ? PTE_X : PTE_W;

        protected_map(process, PVA_IMAGE + i * PAGE_SIZE, block + i * PAGE_SIZE, flags);
    }
}

/* Places and links the parsed object in a new run of the calling task, its pages cleared first
 * so no earlier owner's bytes show. Returns 0 and the entry, or the error. */
static int32_t place(PProcess *process, ElfObject *object, uint32_t *entry)
{
    uint32_t image;
    uint32_t pages;
    uint32_t block;
    const char *missing;

    object->text_align = PAGE_SIZE;
    image = reloc_image_size(object);
    if (image == 0 || image > PVA_PARAMS - PVA_IMAGE) {
        return KERR_NO_SPACE;
    }
    pages = pages_for(image);
    block = PagesTake(pages);
    if (block == 0) {
        return KERR_NO_SPACE;
    }
    memset((void *)block, 0, pages * PAGE_SIZE);
    reloc_place(object, block);
    missing = reloc_resolve(object, PVA_IMAGE, &resolve_slot, NULL);
    if (missing != NULL) {
        console_print("protected: unresolved symbol %s\n", missing);
        return KERR_UNRESOLVED;
    }
    reloc_apply(object, block);
    *entry = entry_of(object);
    if (*entry == 0) {
        return KERR_NOT_PROGRAM;
    }
    map_image(process, object, block, pages);
    return 0;
}

/* Loads the program object of bytes bytes at object into process, whose task is the caller. The
 * object is copied into a scratch run first, since linking writes final addresses into it, so the
 * same object can start any number of processes. */
int32_t protected_load(PProcess *process, const uint32_t *object, uint32_t bytes, uint32_t *entry)
{
    uint32_t scratch = elf_scratch_bytes(bytes);
    uint32_t file;
    ElfObject parsed;
    int32_t result;

    if (bytes == 0 || scratch > UINT32_MAX - bytes - PAGE_SIZE) {
        return KERR_INVALID;
    }
    file = PagesTake(pages_for(bytes + scratch));
    if (file == 0) {
        return KERR_NO_SPACE;
    }
    memcpy((void *)file, object, bytes);
    result = elf_parse((uint8_t *)file, bytes, &parsed, (uint8_t *)file + bytes, scratch);
    if (result == 0) {
        result = place(process, &parsed, entry);
    }
    PagesGive(file);
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
