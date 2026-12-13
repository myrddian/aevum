// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#include "components.h"

int reference_word_valid(uint64_t word)
{
    Microinstruction decoded;
    return cons32_decode(word, &decoded);
}

int run_rtl_suite(int argc, char **argv);

int main(int argc, char **argv)
{
    return run_rtl_suite(argc, argv);
}
