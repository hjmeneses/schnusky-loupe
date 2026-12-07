/*
Schnusky Loupe for OBS
Copyright (C) 2026 hjmeneses

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#pragma once

#include <stdbool.h>

// Screen rectangle in physical pixels (the same space the system cursor uses)
struct loupe_rect {
	double x, y, w, h;
};

// Cached lookup of the window a window/game capture is showing
struct loupe_window_cache {
	void *hwnd;
	char *setting; // the "window" setting the handle was found for
	float retry;   // seconds until the next lookup when nothing was found
};

// Position of the system cursor in physical screen pixels
bool loupe_cursor_pos(double *x, double *y);

// Screen rectangle of a display capture's monitor ("monitor_id" setting)
bool loupe_monitor_rect(const char *monitor_id, struct loupe_rect *out);

// Screen rectangle of the window named by a capture's "window" setting ("title:class:exe")
bool loupe_window_rect(const char *window_setting, bool client_area, struct loupe_window_cache *cache, float seconds,
		       struct loupe_rect *out);

void loupe_window_cache_free(struct loupe_window_cache *cache);
