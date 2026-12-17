/* Amiga icons drawn from the games' own pictures (RES.001; nothing of the games kept here):
 * the program: War Wind's emblem (274), or War Wind II's Tha'Roon (784) without War Wind.
 * (ICON_DRAWER1/2, the races' banners and a soldier's portrait, are only for tools/wwicon: the
 * game drawers on the Amiga get the Workbench's own drawer icon.) Up to 256 colours, with a
 * brighter image for when the icon is selected. */
#ifndef ICONS_H
#define ICONS_H

enum { ICON_PROGRAM, ICON_DRAWER1, ICON_DRAWER2, ICON_LAUNCH };   /* LAUNCH: a project icon that starts the program with GAME=1 or 2 */

/* Write icon `which` to path from the game in dir (War Wind's for ICON_DRAWER1, War Wind II's
 * for ICON_DRAWER2, either for ICON_PROGRAM); 0 on success. */
int iconMake(int which, const char *dir, int game, const char *path);

/* On the Amiga: each icon missing is written: the drawer of the game played (dir), of the games
 * found and of the other game beside them (Games:WarWind and Games:WarWind2), the Workbench's
 * drawer icon; the program's (argv0 + ".info"), from the game; and beside the program a launch
 * icon for each game found, "War Wind" and "War Wind II" (a project with GAME=1 or GAME=2, its
 * default tool the program). Icons already there are left as they are. */
void iconsMakeMissing(const char *argv0, const char *dir);
#endif
