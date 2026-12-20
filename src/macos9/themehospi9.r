/* ThemeHospi9 resources: 48 MB memory partition, menus, and updater/error alerts. */
#include "Processes.r"
#include "Menus.r"
#include "Dialogs.r"
#include "Finder.r"

resource 'SIZE' (-1) {
	reserved,
	acceptSuspendResumeEvents,
	reserved,
	canBackground,
	doesActivateOnFGSwitch,
	backgroundAndForeground,
	dontGetFrontClicks,
	ignoreChildDiedEvents,
	is32BitCompatible,
	isHighLevelEventAware,
	onlyLocalHLEvents,
	notStationeryAware,
	dontUseTextEditServices,
	reserved,
	reserved,
	reserved,
	96 * 1024 * 1024,
	32 * 1024 * 1024
};

resource 'MBAR' (128) {
	{ 128, 129 }
};

resource 'MENU' (128) {
	128, textMenuProc, 0x7FFFFFFD, enabled, apple,
	{
		"About ThemeHospi9...", noIcon, noKey, noMark, plain;
		"-", noIcon, noKey, noMark, plain
	}
};

resource 'MENU' (129) {
	129, textMenuProc, allEnabled, enabled, "File",
	{
		"Fullscreen", noIcon, "F", noMark, plain;
		"-", noIcon, noKey, noMark, plain;
		"Check for Updates...", noIcon, "U", noMark, plain;
		"Choose Version...", noIcon, "V", noMark, plain;
		"-", noIcon, noKey, noMark, plain;
		"Quit", noIcon, "Q", noMark, plain
	}
};

/* 130: Fatal error alert */
resource 'ALRT' (130) {
	{0, 0, 128, 400}, 130,
	{
		OK, visible, sound1;
		OK, visible, sound1;
		OK, visible, sound1;
		OK, visible, sound1
	},
	alertPositionMainScreen
};

resource 'DITL' (130) {
	{
		{94, 316, 114, 384}, Button { enabled, "Quit" };
		{14, 70, 86, 384}, StaticText { disabled, "^0" }
	}
};

/* 131: About ThemeHospi9 */
resource 'ALRT' (131) {
	{0, 0, 146, 400}, 131,
	{
		OK, visible, silent;
		OK, visible, silent;
		OK, visible, silent;
		OK, visible, silent
	},
	alertPositionMainScreen
};

resource 'DITL' (131) {
	{
		{112, 316, 132, 384}, Button { enabled, "OK" };
		{14, 72, 34, 384}, StaticText { disabled, "ThemeHospi9 ^0" };
		{38, 72, 104, 384}, StaticText { disabled,
			"CorsixTH v0.40 engine for PowerPC Mac OS 9.\r"
			"Native GWorld, Sound Manager, Smacker movies & GitHub updater." }
	}
};

/* 132: Updater / non-fatal error alert */
resource 'ALRT' (132) {
	{0, 0, 108, 380}, 132,
	{
		OK, visible, sound1;
		OK, visible, sound1;
		OK, visible, sound1;
		OK, visible, sound1
	},
	alertPositionMainScreen
};

resource 'DITL' (132) {
	{
		{74, 296, 94, 364}, Button { enabled, "OK" };
		{12, 70, 64, 364}, StaticText { disabled, "^0" }
	}
};

/* 137: Updater info note (up to date) */
resource 'ALRT' (137) {
	{0, 0, 120, 390}, 137,
	{
		OK, visible, sound1;
		OK, visible, sound1;
		OK, visible, sound1;
		OK, visible, sound1
	},
	alertPositionMainScreen
};

resource 'DITL' (137) {
	{
		{86, 306, 106, 374}, Button { enabled, "OK" };
		{12, 70, 32, 374}, StaticText { disabled, "^0" };
		{36, 70, 78, 374}, StaticText { disabled, "^1" }
	}
};

/* 139: Update Available confirmation (1 = Update, 2 = Later) */
resource 'ALRT' (139) {
	{0, 0, 152, 420}, 139,
	{
		OK, visible, sound1;
		OK, visible, sound1;
		OK, visible, sound1;
		OK, visible, sound1
	},
	alertPositionMainScreen
};

resource 'DITL' (139) {
	{
		{118, 326, 138, 404}, Button { enabled, "Update" };
		{118, 240, 138, 316}, Button { enabled, "Later" };
		{12, 70, 52, 404}, StaticText { disabled, "^0" };
		{56, 70, 110, 404}, StaticText { disabled, "^1" }
	}
};
