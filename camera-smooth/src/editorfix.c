/*
 * Scenario editor: saving over a scenario a second time crashed the game (the user, 2026-11-30).
 *
 * ScenarioWrite::save_scenario_screen 0x009AFB50 saves the scenario into its mod folder
 * (mods\<name>\scenario\), then opens the Workshop window (PublishWorkshopWin, on its stack at
 * ebp-0x1F2C). For a new mod package it sets the window's package, window +0x1E60 (ebp-0xCC), and
 * calls exec; for a package that already exists ([pkg] | [pkg+4] non-zero, the branch at
 * 0x009B03E4) it calls exec without setting it. exec -> setup_combos -> readPublishInfo then
 * formats "%s\_publishinfo.txt" from (window +0x1E60) + 0x114, whatever the stack held there:
 * an access violation in CprintfArg::GetTextLen (riseofnations.exe+0x64B7A8, read of 0x142).
 * The scenario itself was already written.
 *
 * Fix: at 0x009B03E4 (push dword [ebx+0x114], the first instruction of that branch; ebx is the
 * package) the window's package is set as on the other branch, then the game goes on. Drawing and
 * menus only: nothing of a match.
 */
#include "ron.h"

int g_editorfix_on = 1;
void *g_orig_pub_existing;

/* mov [ebp-0xCC], ebx; then the stolen push and back (the trampoline) */
__asm__(".globl _hk_pub_existing\n"
        "_hk_pub_existing:\n"
        "    movl %ebx, -0xCC(%ebp)\n"
        "    jmp *_g_orig_pub_existing\n");
