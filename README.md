![AirXonix HD](docs/banner.jpg)

<div dir="rtl">

# AirXonix HD

שדרוג למשחק AirXonix (2003): מנוע גרפי חדש עד 4K, מסך רחב אמיתי, תרגום מלא לעברית, דמויות חדשות, אויבים, מכשולים וכוחות.

**[להורדת ההתקנה](../../releases/latest)**

> צריך עותק מותקן של AirXonix גרסה 1.37 המלאה. קובצי המשחק המקורי אינם כלולים כאן. תוכנת ההתקנה מוצאת את העותק שלכם, מעתיקה אותו לתיקייה חדשה ומוסיפה את השדרוג. ההתקנה המקורית לא משתנה.

## מה חדש

- **גרפיקה:** מנוע Direct3D 11 חדש עם תאורה וצללים רכים, השתקפויות, חומרים מפורטים והחלקת קצוות. רוב הטקסטורות נוצרו מחדש.
- **מסך רחב:** תמונה מלאה ב-16:9, בלי מתיחה ובלי פסים שחורים.
- **עברית:** תפריטים, הוראות, הודעות וחלון הפעלה. אפשר לעבור לאנגלית בחלון ההפעלה.
- **שש דמויות:** הכלי המקורי, רובוט, דבורה, חתול מעופף, חייזר ומסוק.
- **אויבים ומכשולים:** עין עוקבת, רוח רפאים שנעלמת, מסורים, לייזר, רחפן שמטיל פצצות ואיים בלוח.
- **כוחות:** מגן, הקפאה ופצצה חכמה.

אפשר לכבות את האויבים, המכשולים והכוחות החדשים בחלון ההפעלה ולשחק במשחק המקורי עם הגרפיקה החדשה.

## מקשים

| מקש | פעולה |
|---|---|
| חצים | תנועה (אפשר לשנות באפשרויות) |
| Esc | השהיה |
| F2 / F3 | שמירה / טעינה |
| F4 | החלפת דמות |
| F12 | צילום מסך |

## התקנה

1. מורידים את קובץ ה-setup מעמוד [Releases](../../releases/latest) ומפעילים.
2. מאשרים את התיקייה של המשחק המקורי (בדרך כלל היא מזוהה לבד).
3. משחקים מהקיצור שעל שולחן העבודה.

הקובץ אינו חתום דיגיטלית, ולכן Windows עשוי להציג אזהרה. דרושים Windows 10 או 11 וכרטיס מסך עם תמיכה ב-Direct3D 11.

</div>

## Screenshots

| | |
|---|---|
| ![](docs/level-12.jpg) | ![](docs/level-8.jpg) |
| ![](docs/laser-and-shield.jpg) | ![](docs/cat.jpg) |
| ![](docs/ufo.jpg) | ![](docs/menu.jpg) |

![Characters](docs/heroes.jpg)

<img src="docs/launcher.png" width="480" alt="Start window">

## English

A remaster of AirXonix (2003): a new Direct3D 11 renderer up to 4K, true widescreen, a full Hebrew translation (English is still available), six playable characters, new enemies, obstacles and power-ups.

**You need your own installed copy of the full AirXonix 1.37.** No file of the original game is in this repository or in the installer. The installer finds your copy, copies it to a new folder and adds the upgrade there. Your original installation is not changed.

**How it works.** `ddraw.dll` is loaded by the game in place of the old DirectDraw library. It checks that the executable is the supported version, patches the game's drawing calls in memory and renders everything itself. The executable on disk is never modified.

**Build.** Visual Studio 2022 Build Tools with the C++ workload, then:

```powershell
./build.ps1
```

This writes `build\ddraw.dll`. Put it with the `hd` folder next to the game's `program.exe`. The setup script is `installer\AirXonixHD.iss` (Inno Setup 6). `tools\make_art.py` generates the textures.

## Credits

AirXonix was made by AxySoft and distributed in Israel by Sinapsa Ltd. This is an unofficial fan project and is not connected with them. The code, textures and 3D models here are new work, made with Claude Code. Code and art are under the [MIT license](LICENSE).
