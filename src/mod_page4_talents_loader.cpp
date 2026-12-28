/*
 * Soulcore Page 4 Talents — Module Script Loader (Step 1 skeleton)
 *
 * Ref: modules/mod-reagent-bank/src/ReagentBank_loader.cpp:1-14
 * Ref: core/modules/CMakeLists.txt:156-168 (replace '-' with '_' -> Addmod_page4_talentsScripts)
 */

// From SC
void AddSC_mod_page4_talents();
void AddSC_mod_page4_talent_effects();
void AddSC_mod_page4_talent_summons();
void AddSC_mod_page4_glyph_effects();

void Addmod_page4_talentsScripts()
{
    AddSC_mod_page4_talents();
    AddSC_mod_page4_talent_effects();
    AddSC_mod_page4_talent_summons();
    AddSC_mod_page4_glyph_effects();
}
