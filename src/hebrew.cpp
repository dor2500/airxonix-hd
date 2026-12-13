// Translation of the text the game prints on its 40x15 character grid.
#include "render.h"
#include <string.h>
#include <map>
static const std::map<std::string, const wchar_t*> words = {
  {"EASY", L"קל"}, {"CLASSIC", L"קלאסי"}, {"MODERN", L"מודרני"}, {"HARD", L"קשה"}, {"EXTREME", L"אקסטרים"}, {"LOAD GAME", L"טעינת משחק"}, {"SAVE GAME", L"שמירת משחק"}, {"Return", L"חזרה"}, {"<empty>", L"‹ריק›"}, {"Levels", L"שלבים"},
  {"ACTIONS:", L"פעולות:"}, {"BUTTONS:", L"מקשים:"}, {"MOVE RIGHT", L"תזוזה ימינה"}, {"MOVE LEFT", L"תזוזה שמאלה"}, {"MOVE BACKWARD", L"תזוזה אחורה"}, {"MOVE FORWARD", L"תזוזה קדימה"}, {"<custom>", L"‹מותאם אישית›"}, {"<default>", L"‹ברירת מחדל›"},
  {"RIGHT ARROW", L"חץ ימינה"}, {"LEFT ARROW", L"חץ שמאלה"}, {"DOWN ARROW", L"חץ למטה"}, {"UP ARROW", L"חץ למעלה"}, {"Your device :", L"כלי הטיס שלך:"}, {"- Soft ball", L"כדור רך"}, {"- Hard ball", L"כדור קשה"}, {"- Mine", L"מוקש"}, {"- Surprise", L"הפתעה"}, {"- Accelerator", L"האצה"}, {"- Life bonus", L"בונוס חיים"}, {"- Score bonus", L"בונוס ניקוד"}, {"- Time bonus", L"בונוס זמן"}, {"- Slow bonus", L"בונוס האטה"},
  {"TAB", L"טאב"}, {"SHIFT", L"שיפט"}, {"PgUp", L"דף למעלה"}, {"PgDown", L"דף למטה"}, {"End", L"סוף"}, {"Home", L"בית"}, {"Num0", L"מקלדת 0"}, {"Num1", L"מקלדת 1"}, {"Num2", L"מקלדת 2"}, {"Num3", L"מקלדת 3"}, {"Num4", L"מקלדת 4"}, {"Num5", L"מקלדת 5"}, {"Num6", L"מקלדת 6"}, {"Num7", L"מקלדת 7"}, {"Num8", L"מקלדת 8"}, {"Num9", L"מקלדת 9"}, {"MUL", L"כפול"}, {"ADD", L"פלוס"}, {"SUB", L"מינוס"}, {"DECIMAL", L"נקודה"}, {"DIV", L"חילוק"}, {"INS", L"הוספה"}, {"DEL", L"מחיקה"},
  {"J1-Righ", L"ג'ויסטיק ימינה"}, {"J1-Left", L"ג'ויסטיק שמאלה"}, {"J1-Down", L"ג'ויסטיק למטה"}, {"J1-Up", L"ג'ויסטיק למעלה"}};
// complete lines, compared with runs of spaces collapsed
struct Line { const char* en; const wchar_t* he; int align; };
static const Line lines[] = {
  {"SELECT THE GAME:", L"בחירת משחק", 1}, {"HIGH SCORES", L"טבלת השיאים", 1}, {"ENTER YOUR NAME", L"הקלידו את שמכם", 1}, {"PRESS ANY KEY", L"לחצו על מקש כלשהו", 1}, {"CUSTOM CONTROLS SETUP", L"הגדרת מקשים", 1}, {"PRESS ENTER TO CONFIRM", L"אישור: Enter", 1}, {"PRESS ESCAPE TO CANCEL", L"ביטול: Esc", 1}, {"PRESS CUSTOM KEY FOR CURRENT ACTION", L"לחצו על המקש הרצוי לפעולה המסומנת", 1},
  {"Select a line and press <Enter>", L"בחרו שורה ולחצו Enter", 1}, {"Select a saved game and press <Enter>", L"בחרו משחק שמור ולחצו Enter", 1}, {"LOAD GAME", L"טעינת משחק", 9}, {"SAVE GAME", L"שמירת משחק", 9}, {"GAME OBJECTS:", L"מה יש במשחק", 1}, {"GAME RULES", L"חוקי המשחק", 1},
  {"You operate the flying device,", L"אתם מטיסים כלי טיס שמרחף מעל לוח המשחק.", 2}, {"which moves above the playing field.", L"המטרה היא למלא את רוב השטח הפתוח.", 2}, {"Your goal is to fill in the majority", L"טסים מעל שטח פתוח, משאירים מאחור שובל,", 2}, {"of the field. To accomplish this, it", L"וסוגרים שטח שאין בו כדורים.", 2},
  {"is necessary to fly above a clear", L"אסור לכדורים לגעת בשובל שלכם,", 2}, {"area, and to cut off an area without", L"ואסור לכם לגעת במוקשים שנעים על השטח המלא.", 2}, {"balls ( thus balls should not cross", L"הזמן בכל שלב מוגבל.", 2}, {"your trajectory ). Avoid contacts", L"אספו בונוסים: חיים, ניקוד, זמן והאטה.", 2},
  {"with mines, which move on the filled", L"חדש: מגן, הקפאה ופצצה חכמה שמופיעים על הלוח.", 2}, {"areas. Playing time for each level", L"חדש: עין עוקבת, רוח רפאים, מסור, לייזר ורחפן.", 2}, {"is limited. Collect bonuses to gain", L"F4 דמות, F5 תלת־ממד, F8 שני מסכים, F9 שוד בשמיים.", 2}, {"life, increase score, time and slow", L"חדש: טורבו, זמן, ניקוד כפול, ומתנה מפתיעה.", 2}, {"down all the balls and mines.", L"בכל שלב חמישי מחכה בוס: מלאו שטח כדי להביס אותו.", 2}};
static bool mirror;
static std::wstring wide(const std::string& s) { wchar_t b[128]; int n = MultiByteToWideChar(1255, 0, s.c_str(), (int)s.size(), b, 127); return std::wstring(b, n); }
void T_Begin(const uint32_t* g) {     // list screens are laid out right to left, the illustrated one is not
  std::string s; for (int i = 0; i < 600; i++) { uint32_t x = g[i] >> 24; s += x ? (char)(x < 0x60 ? x+0x20 : x+0x60) : ' '; }
  mirror = g_set.hebrew && s.find("OBJECTS") == std::string::npos;
}
bool T_Row(const std::string& s, std::wstring& out, int& align) {
  if (g_test) { static std::string seen; std::string k = "\n"+s+"\n"; if (seen.size() < 60000 && seen.find(k) == std::string::npos) { seen += k; logf("line [%s]", s.c_str()); } }
  if (!g_set.hebrew) { for (auto& l : lines) if (s == l.en && l.align == 2) { out = wide(s); align = 0; return true; } return false; }
  if (s.size() > 8 && s.find_first_not_of('-') == std::string::npos) { out.clear(); return true; }
  for (auto& l : lines) if (s == l.en) { if (l.align == 9) return false; out = l.he; align = l.align; return true; }
  return false;
}
std::wstring T_Translate(const std::string& s0, int, int& c0, int& c1, int& align) {
  std::string s = s0; while (s.size() && s.back() == ' ') s.pop_back(); if (s.size() > 3 && s.find_first_not_of('-') == std::string::npos) return L""; if (!g_set.hebrew) return wide(s);
  if (s.size() > 4 && s.find("....") != std::string::npos) {      // high-score names are padded with dots
    bool whole = s.find_first_not_of('.') == std::string::npos && s.size() > 23; while (s.size() && s.back() == '.') s.pop_back(); if (s.empty()) { if (!whole) return L""; s = "-"; } align = 0; c1 = c0+(int)s.size();
  }
  if (mirror && align != 1) { int a = 40-c1, b = 40-c0; c0 = a; c1 = b; align = 2; }
  auto it = words.find(s); if (it != words.end()) return it->second;
  size_t p = s.find(" Level"); if (p != std::string::npos && p && s.find_first_not_of("0123456789 ") == p+1) { std::wstring n = wide(s.substr(0, p)); while (n.size() && n[0] == ' ') n.erase(0, 1); return n+L" שלבים"; }
  if (!s.compare(0, 6, "Level:")) return L"שלב:"+wide(s.substr(6));
  return wide(s);
}
