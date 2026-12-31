/* The keyboard, written down completely in the words of XKB, for programs with a Chromium in them (Discord). Firefox gets a few words that say where the parts are (kbd_keymap in kbd.c), and
 * reads the rest from the files of the image; Chromium reads no files for this, and without the whole text it hears keys but knows no letters.
 * The names of characters are those of xkeyboard-config ("us" and "no"). A key's number is Linux's plus 8. */
#ifndef KEYMAP_HOST
#include "kernel.h"
#endif
/* key: its number, then what it gives alone, with Shift, with AltGr, with both */
static const char PC[] =
    "1 Escape|14 BackSpace BackSpace|15 Tab ISO_Left_Tab|28 Return|29 Control_L|42 Shift_L|54 Shift_R|55 KP_Multiply|56 Alt_L Meta_L|58 Caps_Lock|59 F1|60 F2|61 F3|62 F4|63 F5|64 F6|65 F7|66 F8|67 F9|68 F10|87 F11|88 F12|69 Num_Lock|70 Scroll_Lock|"
    "71 KP_Home KP_7|72 KP_Up KP_8|73 KP_Prior KP_9|74 KP_Subtract|75 KP_Left KP_4|76 KP_Begin KP_5|77 KP_Right KP_6|78 KP_Add|79 KP_End KP_1|80 KP_Down KP_2|81 KP_Next KP_3|82 KP_Insert KP_0|96 KP_Enter|97 Control_R|98 KP_Divide|99 Print|"
    "102 Home|103 Up|104 Prior|105 Left|106 Right|107 End|108 Down|109 Next|110 Insert|111 Delete|113 XF86AudioMute|114 XF86AudioLowerVolume|115 XF86AudioRaiseVolume|119 Pause|125 Super_L|126 Super_R|127 Menu|163 XF86AudioNext|164 XF86AudioPlay|165 XF86AudioPrev|166 XF86AudioStop|";
static const char US[] =
    "2 1 exclam|3 2 at|4 3 numbersign|5 4 dollar|6 5 percent|7 6 asciicircum|8 7 ampersand|9 8 asterisk|10 9 parenleft|11 0 parenright|12 minus underscore|13 equal plus|16 q Q|17 w W|18 e E|19 r R|20 t T|21 y Y|22 u U|23 i I|24 o O|25 p P|26 bracketleft braceleft|27 bracketright braceright|"
    "30 a A|31 s S|32 d D|33 f F|34 g G|35 h H|36 j J|37 k K|38 l L|39 semicolon colon|40 apostrophe quotedbl|41 grave asciitilde|43 backslash bar|44 z Z|45 x X|46 c C|47 v V|48 b B|49 n N|50 m M|51 comma less|52 period greater|53 slash question|57 space space|83 KP_Delete KP_Decimal|86 less greater bar brokenbar|100 Alt_R Meta_R|";
static const char NO[] =
    "2 1 exclam exclamdown onesuperior|3 2 quotedbl at twosuperior|4 3 numbersign sterling threesuperior|5 4 currency dollar onequarter|6 5 percent EuroSign permille|7 6 ampersand yen fiveeighths|8 7 slash braceleft division|9 8 parenleft bracketleft guillemotleft|10 9 parenright bracketright guillemotright|11 0 equal braceright degree|"
    "12 plus question plusminus questiondown|13 backslash dead_grave dead_acute notsign|16 q Q at Greek_OMEGA|17 w W U017F section|18 e E EuroSign cent|19 r R registered trademark|20 t T thorn THORN|21 y Y leftarrow yen|22 u U downarrow uparrow|23 i I rightarrow idotless|24 o O oe OE|25 p P Greek_pi Greek_PI|26 aring Aring dead_diaeresis dead_abovering|27 dead_diaeresis dead_circumflex dead_tilde dead_caron|"
    "30 a A ordfeminine masculine|31 s S ssharp U1E9E|32 d D eth ETH|33 f F dstroke ordfeminine|34 g G eng ENG|35 h H hstroke Hstroke|36 j J dead_hook dead_horn|37 k K kra ampersand|38 l L lstroke Lstroke|39 oslash Oslash dead_acute dead_doubleacute|40 ae AE dead_circumflex dead_caron|41 bar section brokenbar paragraph|43 apostrophe asterisk dead_doubleacute multiply|"
    "44 z Z guillemotleft less|45 x X guillemotright greater|46 c C copyright copyright|47 v V doublelowquotemark singlelowquotemark|48 b B leftdoublequotemark leftsinglequotemark|49 n N rightdoublequotemark rightsinglequotemark|50 m M mu masculine|51 comma semicolon dead_cedilla dead_ogonek|52 period colon ellipsis periodcentered|53 minus underscore endash emdash|57 space space nobreakspace U202F|83 KP_Delete KP_Separator|86 less greater onehalf threequarters|100 ISO_Level3_Shift|";
static const char TYPES[] =
    "xkb_types { virtual_modifiers NumLock,Alt,LevelThree,Super,Meta;\n type \"ONE_LEVEL\" { modifiers= none; };\n type \"TWO_LEVEL\" { modifiers= Shift; map[Shift]= 2; };\n type \"ALPHABETIC\" { modifiers= Shift+Lock; map[Shift]= 2; map[Lock]= 2; };\n"
    " type \"KEYPAD\" { modifiers= Shift+NumLock; map[NumLock]= 2; };\n type \"FOUR_LEVEL\" { modifiers= Shift+LevelThree; map[Shift]= 2; map[LevelThree]= 3; map[Shift+LevelThree]= 4; };\n"
    " type \"FOUR_LEVEL_SEMIALPHABETIC\" { modifiers= Shift+Lock+LevelThree; map[Shift]= 2; map[Lock]= 2; map[LevelThree]= 3; map[Shift+LevelThree]= 4; map[Lock+LevelThree]= 3; preserve[Lock+LevelThree]= Lock; map[Shift+Lock+LevelThree]= 4; preserve[Shift+Lock+LevelThree]= Lock; };\n};\n"
    "xkb_compatibility { virtual_modifiers NumLock,Alt,LevelThree,Super,Meta; interpret.useModMapMods= AnyLevel; interpret.repeat= False;\n"
    " interpret Num_Lock+AnyOf(all) { virtualModifier= NumLock; action= LockMods(modifiers=NumLock); };\n interpret ISO_Level3_Shift+AnyOf(all) { virtualModifier= LevelThree; useModMapMods=level1; action= SetMods(modifiers=LevelThree,clearLocks); };\n"
    " interpret Alt_L+AnyOf(all) { virtualModifier= Alt; action= SetMods(modifiers=modMapMods,clearLocks); };\n interpret Alt_R+AnyOf(all) { virtualModifier= Alt; action= SetMods(modifiers=modMapMods,clearLocks); };\n interpret Super_L+AnyOf(all) { virtualModifier= Super; action= SetMods(modifiers=modMapMods,clearLocks); };\n interpret Super_R+AnyOf(all) { virtualModifier= Super; action= SetMods(modifiers=modMapMods,clearLocks); };\n"
    " interpret Caps_Lock+AnyOfOrNone(all) { action= LockMods(modifiers=Lock); };\n interpret Any+Exactly(Lock) { action= LockMods(modifiers=Lock); };\n interpret Any+AnyOf(all) { action= SetMods(modifiers=modMapMods,clearLocks); };\n};\n";
/* s: a list of keys as above. 0: their numbers, 1: what they give */
static int keys_(char *o, int n, const char *s, int what) {
    int k = 0; while (*s && k < n - 200) {
        int no = atoi(s), m = 1; const char *e = strchr(s, '|'), *c; while (*s != ' ') s++; for (c = s + 1; c < e; c++) m += *c == ' '; if (!what) { k += snprintf(o + k, n - k, " <K%d>= %d;\n", no, no + 8); s = e + 1; continue; }
        k += snprintf(o + k, n - k, " key <K%d> { ", no); if (m == 4) k += snprintf(o + k, n - k, "type= \"%s\", ", (s[2] == ' ' && s[1] >= 'a') || !strncmp(s + 1, "aring", 5) || !strncmp(s + 1, "oslash", 6) || !strncmp(s + 1, "ae ", 3) ? "FOUR_LEVEL_SEMIALPHABETIC" : "FOUR_LEVEL"); k += snprintf(o + k, n - k, "symbols[Group1]= [ ");
        for (s++; s < e; s++) { if (*s == ' ') o[k++] = ',', o[k++] = ' '; else o[k++] = *s; } k += snprintf(o + k, n - k, " ] };\n"); s = e + 1; }
    return k;
}
char *kbd_keymap_all(int norwegian) {      /* to be freed */
    enum { ROOM = 24000 }; char *o = malloc(ROOM); const char *own = norwegian ? NO : US; int k; if (!o) return 0;
    k = snprintf(o, ROOM, "xkb_keymap {\nxkb_keycodes { minimum= 8; maximum= 255;\n"); k += keys_(o + k, ROOM - k, PC, 0); k += keys_(o + k, ROOM - k, own, 0); k += snprintf(o + k, ROOM - k, " indicator 1= \"Caps Lock\";\n indicator 2= \"Num Lock\";\n};\n%s", TYPES);
    k += snprintf(o + k, ROOM - k, "xkb_symbols { name[Group1]= \"%s\";\n", norwegian ? "Norwegian" : "English (US)"); k += keys_(o + k, ROOM - k, PC, 1); k += keys_(o + k, ROOM - k, own, 1);
    snprintf(o + k, ROOM - k, " modifier_map Shift { <K42>, <K54> };\n modifier_map Lock { <K58> };\n modifier_map Control { <K29>, <K97> };\n modifier_map Mod1 { <K56>%s };\n modifier_map Mod2 { <K69> };\n modifier_map Mod4 { <K125>, <K126> };\n%s};\n};\n", norwegian ? "" : ", <K100>", norwegian ? " modifier_map Mod5 { <K100> };\n" : ""); return o;
}
