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

#include "cursor.h"

#include <obs-module.h>
#include <util/bmem.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <string.h>

void loupe_window_cache_free(struct loupe_window_cache *cache)
{
	bfree(cache->setting);
	cache->setting = NULL;
	cache->hwnd = NULL;
	cache->retry = 0.0f;
}

#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dwmapi.h>

// OBS es "per-monitor DPI aware": el cursor, los monitores y las ventanas vienen en pixeles
// físicos, los mismos que captura. Por eso no hace falta corregir escala de pantalla.
bool loupe_cursor_pos(double *x, double *y)
{
	POINT p;
	if (!GetCursorPos(&p))
		return false;
	*x = (double)p.x;
	*y = (double)p.y;
	return true;
}

/* ------------------------------------------------------------------------- */
/* Monitor de una captura de pantalla                                        */

struct monitor_search {
	const char *id;
	bool found;
	RECT rect;
};

// Mismo identificador que guarda la captura de pantalla de OBS en "monitor_id": el DeviceID de
// la interfaz del monitor, o el nombre GDI (\\.\DISPLAYn) si ese no existe
static BOOL CALLBACK monitor_enum(HMONITOR handle, HDC hdc, LPRECT rect, LPARAM param)
{
	UNUSED_PARAMETER(hdc);
	struct monitor_search *s = (struct monitor_search *)param;

	MONITORINFOEXA mi;
	mi.cbSize = sizeof(mi);
	if (!GetMonitorInfoA(handle, (LPMONITORINFO)&mi))
		return TRUE;

	DISPLAY_DEVICEA device;
	device.cb = sizeof(device);
	bool match = false;
	if (EnumDisplayDevicesA(mi.szDevice, 0, &device, EDD_GET_DEVICE_INTERFACE_NAME))
		match = strcmp(s->id, device.DeviceID) == 0;
	if (!match)
		match = strcmp(s->id, mi.szDevice) == 0;

	if (match) {
		s->found = true;
		s->rect = *rect;
		return FALSE;
	}
	return TRUE;
}

bool loupe_monitor_rect(const char *monitor_id, struct loupe_rect *out)
{
	if (!monitor_id || !*monitor_id)
		return false;
	struct monitor_search s = {.id = monitor_id};
	EnumDisplayMonitors(NULL, NULL, monitor_enum, (LPARAM)&s);
	if (!s.found)
		return false;
	out->x = s.rect.left;
	out->y = s.rect.top;
	out->w = s.rect.right - s.rect.left;
	out->h = s.rect.bottom - s.rect.top;
	return out->w > 0 && out->h > 0;
}

/* ------------------------------------------------------------------------- */
/* Ventana de una captura de ventana o de juego                              */

// El ajuste "window" es "título:clase:ejecutable", con ':' escrito como #3A y '#' como #22
static char *decode_part(const char *src)
{
	struct dstr str = {0};
	dstr_copy(&str, src);
	dstr_replace(&str, "#3A", ":");
	dstr_replace(&str, "#22", "#");
	return str.array ? str.array : bstrdup("");
}

struct window_search {
	char *title, *cls, *exe;
	HWND best;
	int best_score;
};

static char *window_class(HWND hwnd)
{
	wchar_t buf[256];
	int n = GetClassNameW(hwnd, buf, 256);
	if (n <= 0)
		return NULL;
	char *out = NULL;
	os_wcs_to_utf8_ptr(buf, (size_t)n, &out);
	return out;
}

static char *window_title(HWND hwnd)
{
	int len = GetWindowTextLengthW(hwnd);
	if (len <= 0)
		return NULL;
	wchar_t *buf = bmalloc(sizeof(wchar_t) * ((size_t)len + 1));
	int n = GetWindowTextW(hwnd, buf, len + 1);
	char *out = NULL;
	if (n > 0)
		os_wcs_to_utf8_ptr(buf, (size_t)n, &out);
	bfree(buf);
	return out;
}

static char *window_exe(HWND hwnd)
{
	DWORD pid = 0;
	GetWindowThreadProcessId(hwnd, &pid);
	if (!pid)
		return NULL;
	HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
	if (!process)
		return NULL;
	wchar_t path[MAX_PATH];
	DWORD size = MAX_PATH;
	char *out = NULL;
	if (QueryFullProcessImageNameW(process, 0, path, &size)) {
		const wchar_t *name = wcsrchr(path, L'\\');
		name = name ? name + 1 : path;
		os_wcs_to_utf8_ptr(name, 0, &out);
	}
	CloseHandle(process);
	return out;
}

// Se queda con la ventana que más coincide: el ejecutable pesa más que la clase, y la clase más
// que el título (el título cambia, p. ej. con el nombre del documento abierto)
static BOOL CALLBACK window_enum(HWND hwnd, LPARAM param)
{
	struct window_search *s = (struct window_search *)param;
	if (!IsWindowVisible(hwnd) || GetAncestor(hwnd, GA_ROOT) != hwnd)
		return TRUE;

	char *cls = window_class(hwnd);
	bool class_match = cls && *s->cls && strcmp(cls, s->cls) == 0;
	bfree(cls);
	if (!class_match && !*s->exe)
		return TRUE;

	char *exe = window_exe(hwnd);
	bool exe_match = exe && *s->exe && astrcmpi(exe, s->exe) == 0;
	bfree(exe);
	if (!class_match && !exe_match)
		return TRUE;

	char *title = window_title(hwnd);
	bool title_match = title && *s->title && strcmp(title, s->title) == 0;
	bfree(title);

	int score = (exe_match ? 4 : 0) + (class_match ? 2 : 0) + (title_match ? 1 : 0);
	if (score > s->best_score) {
		s->best_score = score;
		s->best = hwnd;
	}
	return TRUE;
}

static HWND find_window(const char *setting)
{
	char **parts = strlist_split(setting, ':', true);
	if (!parts || !parts[0] || !parts[1] || !parts[2]) {
		strlist_free(parts);
		return NULL;
	}
	struct window_search s = {0};
	s.title = decode_part(parts[0]);
	s.cls = decode_part(parts[1]);
	s.exe = decode_part(parts[2]);
	strlist_free(parts);

	EnumWindows(window_enum, (LPARAM)&s);

	bfree(s.title);
	bfree(s.cls);
	bfree(s.exe);
	return s.best;
}

bool loupe_window_rect(const char *window_setting, bool client_area, struct loupe_window_cache *cache, float seconds,
		       struct loupe_rect *out)
{
	if (!window_setting || !*window_setting) {
		loupe_window_cache_free(cache);
		return false;
	}

	// Otra ventana elegida, o la que teníamos ya se cerró: buscar de nuevo
	if (!cache->setting || strcmp(cache->setting, window_setting) != 0) {
		loupe_window_cache_free(cache);
		cache->setting = bstrdup(window_setting);
	} else if (cache->hwnd && !IsWindow((HWND)cache->hwnd)) {
		cache->hwnd = NULL;
	}

	if (!cache->hwnd) {
		cache->retry -= seconds;
		if (cache->retry > 0.0f)
			return false;
		cache->hwnd = find_window(window_setting);
		if (!cache->hwnd) {
			cache->retry = 1.0f; // EnumWindows no es gratis: no lo repetimos en cada cuadro
			return false;
		}
	}

	HWND hwnd = (HWND)cache->hwnd;
	if (IsIconic(hwnd))
		return false;

	RECT r;
	if (client_area) {
		if (!GetClientRect(hwnd, &r))
			return false;
		POINT tl = {r.left, r.top};
		POINT br = {r.right, r.bottom};
		ClientToScreen(hwnd, &tl);
		ClientToScreen(hwnd, &br);
		r.left = tl.x;
		r.top = tl.y;
		r.right = br.x;
		r.bottom = br.y;
	} else if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r)))) {
		if (!GetWindowRect(hwnd, &r))
			return false;
	}

	out->x = r.left;
	out->y = r.top;
	out->w = r.right - r.left;
	out->h = r.bottom - r.top;
	return out->w > 0 && out->h > 0;
}

#else

// macOS y Linux: todavía sin cursor del sistema; la lente se puede mover con un punto fijo
bool loupe_cursor_pos(double *x, double *y)
{
	UNUSED_PARAMETER(x);
	UNUSED_PARAMETER(y);
	return false;
}

bool loupe_monitor_rect(const char *monitor_id, struct loupe_rect *out)
{
	UNUSED_PARAMETER(monitor_id);
	UNUSED_PARAMETER(out);
	return false;
}

bool loupe_window_rect(const char *window_setting, bool client_area, struct loupe_window_cache *cache, float seconds,
		       struct loupe_rect *out)
{
	UNUSED_PARAMETER(window_setting);
	UNUSED_PARAMETER(client_area);
	UNUSED_PARAMETER(cache);
	UNUSED_PARAMETER(seconds);
	UNUSED_PARAMETER(out);
	return false;
}

#endif
