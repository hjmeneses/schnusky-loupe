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

#include <obs-module.h>
#include <graphics/vec2.h>
#include <graphics/vec4.h>
#include <util/platform.h>
#include <plugin-support.h>
#include <math.h>
#include <string.h>

#include "cursor.h"

#define S_VISIBLE "visible"
#define S_FOLLOW "follow"
#define S_FIXED_X "fixed_x"
#define S_FIXED_Y "fixed_y"
#define S_AREA "area"
#define S_AREA_X "area_x"
#define S_AREA_Y "area_y"
#define S_AREA_W "area_w"
#define S_AREA_H "area_h"
#define S_HIDE_OUTSIDE "hide_outside"
#define S_SHAPE "shape"
#define S_WIDTH "lens_width"
#define S_HEIGHT "lens_height"
#define S_MAG "magnification"
#define S_FISHEYE "fisheye"
#define S_STYLE "style"
#define S_BEZEL "bezel"
#define S_REFRACTION "refraction"
#define S_RIM "rim"
#define S_BORDER "border"
#define S_BORDER_COLOR "border_color"
#define S_SHADOW "shadow"
#define S_SHADOW_SIZE "shadow_size"
#define S_SMOOTHING "smoothing"
#define S_GUIDES "guides"

enum follow_mode { FOLLOW_MOUSE = 0, FOLLOW_FIXED = 1 };
enum area_mode { AREA_AUTO = 0, AREA_MANUAL = 1 };
enum lens_shape { SHAPE_CIRCLE = 0, SHAPE_SQUIRCLE = 1, SHAPE_ROUNDED = 2 };
enum lens_style { STYLE_GLASS = 0, STYLE_FLAT = 1 };

#define MAG_MIN 1.25
#define MAG_MAX 8.0
#define MAG_STEP 1.25    // cada tecla de aumento multiplica o divide por esto
#define APPEAR_TIME 0.18 // segundos que tarda la lente en abrir o cerrar
#define LENS_SIZE_MIN 40.0
#define LENS_SIZE_MAX 2000.0
#define LENS_SIZE_STEP 1.15 // cada tecla de tamaño multiplica o divide por esto

struct loupe {
	obs_source_t *context;

	gs_effect_t *effect;
	gs_eparam_t *p_size, *p_cursor, *p_center, *p_half, *p_radius, *p_power, *p_mag, *p_fisheye, *p_bezel,
		*p_refraction, *p_rim, *p_border, *p_border_color, *p_shadow, *p_shadow_size;

	// Ajustes
	int follow;
	double fixed_x, fixed_y; // % de la fuente
	int area;
	struct loupe_rect manual;
	bool hide_outside;
	int shape;
	double lens_w, lens_h;
	double mag;
	double fisheye;
	int style;
	double bezel, refraction, rim;
	double border;
	struct vec4 border_color;
	double shadow, shadow_size;
	double smoothing;
	bool guides;

	// Estado (lo escriben las teclas rápidas desde su hilo; un bool o double suelto basta)
	volatile bool visible;
	volatile bool held;
	volatile double mag_target;
	volatile double w_target, h_target;

	double mag_cur;
	double w_cur, h_cur; // tamaño de la lente, suavizado
	bool guide;          // solo se dibuja el contorno (la fuente no está al aire)
	double appear;       // 0 = cerrada, 1 = abierta
	double cx, cy;       // punto ampliado, suavizado, en px de la fuente
	bool have_point;
	bool inside; // el cursor está sobre lo que muestra la fuente

	struct loupe_window_cache window;

	obs_hotkey_id hk_toggle, hk_hold, hk_in, hk_out, hk_bigger, hk_smaller;
};

static const char *loupe_get_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("Loupe");
}

/* ------------------------------------------------------------------------- */
/* Teclas rápidas                                                            */

static void store_bool(struct loupe *l, const char *key, bool value)
{
	obs_data_t *s = obs_source_get_settings(l->context);
	obs_data_set_bool(s, key, value);
	obs_data_release(s);
}

static void store_mag(struct loupe *l, double value)
{
	obs_data_t *s = obs_source_get_settings(l->context);
	obs_data_set_double(s, S_MAG, value);
	obs_data_release(s);
}

static void hotkey_toggle(void *data, obs_hotkey_id id, obs_hotkey_t *hotkey, bool pressed)
{
	UNUSED_PARAMETER(id);
	UNUSED_PARAMETER(hotkey);
	struct loupe *l = data;
	if (!pressed)
		return;
	l->visible = !l->visible;
	store_bool(l, S_VISIBLE, l->visible);
}

static void hotkey_hold(void *data, obs_hotkey_id id, obs_hotkey_t *hotkey, bool pressed)
{
	UNUSED_PARAMETER(id);
	UNUSED_PARAMETER(hotkey);
	struct loupe *l = data;
	l->held = pressed;
}

static void hotkey_mag(struct loupe *l, double factor)
{
	double m = l->mag_target * factor;
	if (m < MAG_MIN)
		m = MAG_MIN;
	if (m > MAG_MAX)
		m = MAG_MAX;
	l->mag_target = m;
	store_mag(l, m);
}

static void hotkey_in(void *data, obs_hotkey_id id, obs_hotkey_t *hotkey, bool pressed)
{
	UNUSED_PARAMETER(id);
	UNUSED_PARAMETER(hotkey);
	if (pressed)
		hotkey_mag(data, MAG_STEP);
}

static void hotkey_out(void *data, obs_hotkey_id id, obs_hotkey_t *hotkey, bool pressed)
{
	UNUSED_PARAMETER(id);
	UNUSED_PARAMETER(hotkey);
	if (pressed)
		hotkey_mag(data, 1.0 / MAG_STEP);
}

// Cambia ancho y alto en la misma proporción, sin pasarse de los límites
static void hotkey_size(struct loupe *l, double factor)
{
	double w = l->w_target, h = l->h_target;
	double f = factor;
	if (fmax(w, h) * f > LENS_SIZE_MAX)
		f = LENS_SIZE_MAX / fmax(w, h);
	if (fmin(w, h) * f < LENS_SIZE_MIN)
		f = LENS_SIZE_MIN / fmin(w, h);
	w = round(w * f);
	h = round(h * f);
	l->w_target = w;
	l->h_target = h;
	obs_data_t *s = obs_source_get_settings(l->context);
	obs_data_set_int(s, S_WIDTH, (long long)w);
	obs_data_set_int(s, S_HEIGHT, (long long)h);
	obs_data_release(s);
}

static void hotkey_bigger(void *data, obs_hotkey_id id, obs_hotkey_t *hotkey, bool pressed)
{
	UNUSED_PARAMETER(id);
	UNUSED_PARAMETER(hotkey);
	if (pressed)
		hotkey_size(data, LENS_SIZE_STEP);
}

static void hotkey_smaller(void *data, obs_hotkey_id id, obs_hotkey_t *hotkey, bool pressed)
{
	UNUSED_PARAMETER(id);
	UNUSED_PARAMETER(hotkey);
	if (pressed)
		hotkey_size(data, 1.0 / LENS_SIZE_STEP);
}

/* ------------------------------------------------------------------------- */
/* Vida del filtro                                                           */

static void loupe_update(void *data, obs_data_t *settings)
{
	struct loupe *l = data;

	l->visible = obs_data_get_bool(settings, S_VISIBLE);
	l->follow = (int)obs_data_get_int(settings, S_FOLLOW);
	l->fixed_x = obs_data_get_double(settings, S_FIXED_X);
	l->fixed_y = obs_data_get_double(settings, S_FIXED_Y);
	l->area = (int)obs_data_get_int(settings, S_AREA);
	l->manual.x = (double)obs_data_get_int(settings, S_AREA_X);
	l->manual.y = (double)obs_data_get_int(settings, S_AREA_Y);
	l->manual.w = (double)obs_data_get_int(settings, S_AREA_W);
	l->manual.h = (double)obs_data_get_int(settings, S_AREA_H);
	l->hide_outside = obs_data_get_bool(settings, S_HIDE_OUTSIDE);
	l->shape = (int)obs_data_get_int(settings, S_SHAPE);
	l->lens_w = (double)obs_data_get_int(settings, S_WIDTH);
	l->lens_h = (double)obs_data_get_int(settings, S_HEIGHT);
	l->w_target = l->lens_w;
	l->h_target = l->lens_h;
	l->guides = obs_data_get_bool(settings, S_GUIDES);
	l->mag = obs_data_get_double(settings, S_MAG);
	l->mag_target = l->mag;
	l->fisheye = obs_data_get_double(settings, S_FISHEYE);
	l->style = (int)obs_data_get_int(settings, S_STYLE);
	l->bezel = obs_data_get_double(settings, S_BEZEL);
	l->refraction = obs_data_get_double(settings, S_REFRACTION);
	l->rim = obs_data_get_double(settings, S_RIM);
	l->border = obs_data_get_double(settings, S_BORDER);
	vec4_from_rgba_srgb(&l->border_color, (uint32_t)obs_data_get_int(settings, S_BORDER_COLOR));
	l->shadow = obs_data_get_double(settings, S_SHADOW);
	l->shadow_size = obs_data_get_double(settings, S_SHADOW_SIZE);
	l->smoothing = obs_data_get_double(settings, S_SMOOTHING);
}

static void *loupe_create(obs_data_t *settings, obs_source_t *context)
{
	struct loupe *l = bzalloc(sizeof(*l));
	l->context = context;

	char *path = obs_module_file("effects/loupe.effect");
	obs_enter_graphics();
	l->effect = gs_effect_create_from_file(path, NULL);
	obs_leave_graphics();
	bfree(path);
	if (!l->effect) {
		obs_log(LOG_ERROR, "could not load effects/loupe.effect");
		bfree(l);
		return NULL;
	}

	gs_effect_t *e = l->effect;
	l->p_size = gs_effect_get_param_by_name(e, "size");
	l->p_cursor = gs_effect_get_param_by_name(e, "cursor");
	l->p_center = gs_effect_get_param_by_name(e, "lens_center");
	l->p_half = gs_effect_get_param_by_name(e, "lens_half");
	l->p_radius = gs_effect_get_param_by_name(e, "radius");
	l->p_power = gs_effect_get_param_by_name(e, "power");
	l->p_mag = gs_effect_get_param_by_name(e, "mag");
	l->p_fisheye = gs_effect_get_param_by_name(e, "fisheye");
	l->p_bezel = gs_effect_get_param_by_name(e, "bezel");
	l->p_refraction = gs_effect_get_param_by_name(e, "refraction");
	l->p_rim = gs_effect_get_param_by_name(e, "rim");
	l->p_border = gs_effect_get_param_by_name(e, "border");
	l->p_border_color = gs_effect_get_param_by_name(e, "border_color");
	l->p_shadow = gs_effect_get_param_by_name(e, "shadow");
	l->p_shadow_size = gs_effect_get_param_by_name(e, "shadow_size");

	loupe_update(l, settings);
	l->mag_cur = l->mag;
	l->w_cur = l->w_target;
	l->h_cur = l->h_target;

	l->hk_toggle = l->hk_hold = l->hk_in = l->hk_out = l->hk_bigger = l->hk_smaller = OBS_INVALID_HOTKEY_ID;
	return l;
}

static void unregister_hotkeys(struct loupe *l)
{
	obs_hotkey_id *ids[] = {&l->hk_toggle, &l->hk_hold, &l->hk_in, &l->hk_out, &l->hk_bigger, &l->hk_smaller};
	for (size_t i = 0; i < sizeof(ids) / sizeof(ids[0]); i++) {
		if (*ids[i] != OBS_INVALID_HOTKEY_ID)
			obs_hotkey_unregister(*ids[i]);
		*ids[i] = OBS_INVALID_HOTKEY_ID;
	}
}

// OBS carga los filtros como fuentes privadas, que no pueden tener teclas rápidas: se registran
// en la fuente a la que se agrega el filtro (y ahí se guardan sus combinaciones)
static void loupe_filter_add(void *data, obs_source_t *parent)
{
	struct loupe *l = data;
	unregister_hotkeys(l);
	l->hk_toggle = obs_hotkey_register_source(parent, "SchnuskyLoupe.Toggle", obs_module_text("Hotkey.Toggle"),
						  hotkey_toggle, l);
	l->hk_hold = obs_hotkey_register_source(parent, "SchnuskyLoupe.Hold", obs_module_text("Hotkey.Hold"),
						hotkey_hold, l);
	l->hk_in = obs_hotkey_register_source(parent, "SchnuskyLoupe.ZoomIn", obs_module_text("Hotkey.ZoomIn"),
					      hotkey_in, l);
	l->hk_out = obs_hotkey_register_source(parent, "SchnuskyLoupe.ZoomOut", obs_module_text("Hotkey.ZoomOut"),
					       hotkey_out, l);
	l->hk_bigger = obs_hotkey_register_source(parent, "SchnuskyLoupe.Bigger", obs_module_text("Hotkey.Bigger"),
						  hotkey_bigger, l);
	l->hk_smaller = obs_hotkey_register_source(parent, "SchnuskyLoupe.Smaller", obs_module_text("Hotkey.Smaller"),
						   hotkey_smaller, l);
}

static void loupe_filter_remove(void *data, obs_source_t *parent)
{
	UNUSED_PARAMETER(parent);
	unregister_hotkeys(data);
}

static void loupe_destroy(void *data)
{
	struct loupe *l = data;
	unregister_hotkeys(l);
	loupe_window_cache_free(&l->window);
	obs_enter_graphics();
	gs_effect_destroy(l->effect);
	obs_leave_graphics();
	bfree(l);
}

/* ------------------------------------------------------------------------- */
/* Dónde está el cursor dentro de la fuente                                  */

// Rectángulo de pantalla que muestra la fuente: automático según el tipo de captura, o el manual
static bool capture_rect(struct loupe *l, obs_source_t *parent, float seconds, struct loupe_rect *out)
{
	if (l->area == AREA_MANUAL) {
		*out = l->manual;
		return out->w > 0 && out->h > 0;
	}

	const char *id = obs_source_get_unversioned_id(parent);
	if (!id)
		return false;

	obs_data_t *s = obs_source_get_settings(parent);
	bool ok = false;
	if (strcmp(id, "monitor_capture") == 0) {
		ok = loupe_monitor_rect(obs_data_get_string(s, "monitor_id"), out);
	} else if (strcmp(id, "window_capture") == 0) {
		ok = loupe_window_rect(obs_data_get_string(s, "window"), obs_data_get_bool(s, "client_area"),
				       &l->window, seconds, out);
	} else if (strcmp(id, "game_capture") == 0) {
		// Solo con "capturar ventana específica"; la captura de juego toma el área de cliente
		if (strcmp(obs_data_get_string(s, "capture_mode"), "window") == 0)
			ok = loupe_window_rect(obs_data_get_string(s, "window"), true, &l->window, seconds, out);
	}
	obs_data_release(s);
	return ok;
}

// Punto a ampliar en px de la fuente; false si no se sabe (la lente se cierra)
static bool target_point(struct loupe *l, obs_source_t *parent, float seconds, double sw, double sh, double *x,
			 double *y, bool *inside)
{
	if (l->follow == FOLLOW_FIXED) {
		*x = l->fixed_x * 0.01 * sw;
		*y = l->fixed_y * 0.01 * sh;
		*inside = true;
		return true;
	}

	struct loupe_rect r;
	double mx, my;
	if (!capture_rect(l, parent, seconds, &r) || !loupe_cursor_pos(&mx, &my))
		return false;

	*x = (mx - r.x) * sw / r.w;
	*y = (my - r.y) * sh / r.h;
	*inside = *x >= 0.0 && *y >= 0.0 && *x < sw && *y < sh;
	return true;
}

static double clampd(double v, double lo, double hi)
{
	return v < lo ? lo : (v > hi ? hi : v);
}

// Acerca v a target con una constante de tiempo tau (s), igual a cualquier fps
static double approach(double v, double target, double tau, double seconds)
{
	if (tau <= 0.0)
		return target;
	return target + (v - target) * exp(-seconds / tau);
}

static void loupe_tick(void *data, float seconds)
{
	struct loupe *l = data;
	obs_source_t *parent = obs_filter_get_parent(l->context);
	obs_source_t *target = obs_filter_get_target(l->context);
	if (!parent || !target)
		return;

	const double sw = (double)obs_source_get_base_width(target);
	const double sh = (double)obs_source_get_base_height(target);
	if (sw <= 0.0 || sh <= 0.0)
		return;

	double tx, ty;
	bool inside = false;
	bool known = target_point(l, parent, seconds, sw, sh, &tx, &ty, &inside);
	l->inside = known && inside;

	if (known) {
		// Afuera de la fuente, el punto se queda en la orilla por donde salió
		tx = clampd(tx, 0.0, sw);
		ty = clampd(ty, 0.0, sh);
		if (!l->have_point || l->appear <= 0.0) {
			l->cx = tx;
			l->cy = ty;
			l->have_point = true;
		} else {
			// Suavizado 0..1 → hasta 0.25 s de constante de tiempo
			const double tau = l->smoothing * 0.25;
			l->cx = approach(l->cx, tx, tau, seconds);
			l->cy = approach(l->cy, ty, tau, seconds);
		}
	}

	const bool placed = known && (l->inside || !l->hide_outside);
	const bool want = placed && (l->visible || l->held);
	const double step = seconds / APPEAR_TIME;
	l->appear = want ? fmin(1.0, l->appear + step) : fmax(0.0, l->appear - step);

	// Con la lente oculta, un contorno muestra dónde va a aparecer; nunca al aire
	l->guide = l->guides && placed && !want && !obs_source_active(parent);

	l->mag_cur = approach(l->mag_cur, l->mag_target, 0.12, seconds);
	l->w_cur = approach(l->w_cur, l->w_target, 0.12, seconds);
	l->h_cur = approach(l->h_cur, l->h_target, 0.12, seconds);
}

/* ------------------------------------------------------------------------- */
/* Dibujo                                                                    */

static double ease_out(double t)
{
	double u = 1.0 - t;
	return 1.0 - u * u * u;
}

// Centro de la lente: sobre el punto, pero sin salirse de la fuente. Si la lente es más grande
// que la fuente en un eje, queda centrada en ese eje.
static double lens_axis(double point, double half, double size)
{
	if (half * 2.0 >= size)
		return size * 0.5;
	return clampd(point, half, size - half);
}

static void loupe_render(void *data, gs_effect_t *unused)
{
	UNUSED_PARAMETER(unused);
	struct loupe *l = data;
	obs_source_t *target = obs_filter_get_target(l->context);
	const uint32_t w = target ? obs_source_get_base_width(target) : 0;
	const uint32_t h = target ? obs_source_get_base_height(target) : 0;

	const bool guide = l->appear <= 0.0 && l->guide;
	if ((l->appear <= 0.0 && !guide) || !l->have_point || !w || !h) {
		obs_source_skip_video_filter(l->context);
		return;
	}

	// El contorno guía va a tamaño completo, sin aumento ni sombra
	const double e = guide ? 1.0 : ease_out(l->appear);
	const double hw = l->w_cur * 0.5 * e;
	const double hh = l->h_cur * 0.5 * e;
	const double mag = 1.0 + (l->mag_cur - 1.0) * e;

	double radius, power;
	const double minhalf = fmin(hw, hh);
	switch (l->shape) {
	case SHAPE_SQUIRCLE:
		radius = minhalf;
		power = 4.0;
		break;
	case SHAPE_ROUNDED:
		radius = minhalf * 0.35;
		power = 2.0;
		break;
	default:
		radius = minhalf;
		power = 2.0;
		break;
	}

	const bool glass = l->style == STYLE_GLASS;
	struct vec2 v;

	if (!obs_source_process_filter_begin(l->context, GS_RGBA, OBS_ALLOW_DIRECT_RENDERING))
		return;

	vec2_set(&v, (float)w, (float)h);
	gs_effect_set_vec2(l->p_size, &v);
	vec2_set(&v, (float)l->cx, (float)l->cy);
	gs_effect_set_vec2(l->p_cursor, &v);
	vec2_set(&v, (float)lens_axis(l->cx, hw, w), (float)lens_axis(l->cy, hh, h));
	gs_effect_set_vec2(l->p_center, &v);
	vec2_set(&v, (float)hw, (float)hh);
	gs_effect_set_vec2(l->p_half, &v);
	gs_effect_set_float(l->p_radius, (float)radius);
	gs_effect_set_float(l->p_power, (float)power);
	gs_effect_set_float(l->p_mag, (float)mag);
	gs_effect_set_float(l->p_fisheye, (float)l->fisheye);
	gs_effect_set_float(l->p_bezel, glass ? (float)(l->bezel * e) : 0.0f);
	gs_effect_set_float(l->p_refraction, glass ? (float)l->refraction : 0.0f);
	gs_effect_set_float(l->p_rim, glass ? (float)l->rim : 0.0f);
	gs_effect_set_float(l->p_border, (float)l->border);
	gs_effect_set_vec4(l->p_border_color, &l->border_color);
	gs_effect_set_float(l->p_shadow, guide ? 0.0f : (float)(l->shadow * e));
	gs_effect_set_float(l->p_shadow_size, (float)l->shadow_size);

	obs_source_process_filter_tech_end(l->context, l->effect, w, h, guide ? "Guide" : "Draw");
}

/* ------------------------------------------------------------------------- */
/* Propiedades                                                               */

static bool follow_changed(obs_properties_t *props, obs_property_t *p, obs_data_t *settings)
{
	UNUSED_PARAMETER(p);
	const bool mouse = obs_data_get_int(settings, S_FOLLOW) == FOLLOW_MOUSE;
	const bool manual = obs_data_get_int(settings, S_AREA) == AREA_MANUAL;
	obs_property_set_visible(obs_properties_get(props, S_FIXED_X), !mouse);
	obs_property_set_visible(obs_properties_get(props, S_FIXED_Y), !mouse);
	obs_property_set_visible(obs_properties_get(props, S_AREA), mouse);
	obs_property_set_visible(obs_properties_get(props, S_HIDE_OUTSIDE), mouse);
	obs_property_set_visible(obs_properties_get(props, S_AREA_X), mouse && manual);
	obs_property_set_visible(obs_properties_get(props, S_AREA_Y), mouse && manual);
	obs_property_set_visible(obs_properties_get(props, S_AREA_W), mouse && manual);
	obs_property_set_visible(obs_properties_get(props, S_AREA_H), mouse && manual);
	return true;
}

static bool style_changed(obs_properties_t *props, obs_property_t *p, obs_data_t *settings)
{
	UNUSED_PARAMETER(p);
	const bool glass = obs_data_get_int(settings, S_STYLE) == STYLE_GLASS;
	obs_property_set_visible(obs_properties_get(props, S_BEZEL), glass);
	obs_property_set_visible(obs_properties_get(props, S_REFRACTION), glass);
	obs_property_set_visible(obs_properties_get(props, S_RIM), glass);
	return true;
}

static obs_properties_t *loupe_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();
	obs_property_t *p;

	obs_properties_add_bool(props, S_VISIBLE, obs_module_text("Visible"));
	p = obs_properties_add_bool(props, S_GUIDES, obs_module_text("Guides"));
	obs_property_set_long_description(p, obs_module_text("Guides.Description"));

	p = obs_properties_add_list(props, S_FOLLOW, obs_module_text("Follow"), OBS_COMBO_TYPE_LIST,
				    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Follow.Mouse"), FOLLOW_MOUSE);
	obs_property_list_add_int(p, obs_module_text("Follow.Fixed"), FOLLOW_FIXED);
	obs_property_set_modified_callback(p, follow_changed);

	obs_properties_add_float_slider(props, S_FIXED_X, obs_module_text("FixedX"), 0.0, 100.0, 0.1);
	obs_properties_add_float_slider(props, S_FIXED_Y, obs_module_text("FixedY"), 0.0, 100.0, 0.1);

	p = obs_properties_add_list(props, S_AREA, obs_module_text("Area"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Area.Auto"), AREA_AUTO);
	obs_property_list_add_int(p, obs_module_text("Area.Manual"), AREA_MANUAL);
	obs_property_set_long_description(p, obs_module_text("Area.Description"));
	obs_property_set_modified_callback(p, follow_changed);
	obs_properties_add_int(props, S_AREA_X, obs_module_text("AreaX"), -32768, 32768, 1);
	obs_properties_add_int(props, S_AREA_Y, obs_module_text("AreaY"), -32768, 32768, 1);
	obs_properties_add_int(props, S_AREA_W, obs_module_text("AreaW"), 1, 32768, 1);
	obs_properties_add_int(props, S_AREA_H, obs_module_text("AreaH"), 1, 32768, 1);
	obs_properties_add_bool(props, S_HIDE_OUTSIDE, obs_module_text("HideOutside"));

	p = obs_properties_add_list(props, S_SHAPE, obs_module_text("Shape"), OBS_COMBO_TYPE_LIST,
				    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Shape.Circle"), SHAPE_CIRCLE);
	obs_property_list_add_int(p, obs_module_text("Shape.Squircle"), SHAPE_SQUIRCLE);
	obs_property_list_add_int(p, obs_module_text("Shape.Rounded"), SHAPE_ROUNDED);

	obs_properties_add_int_slider(props, S_WIDTH, obs_module_text("Width"), 40, 2000, 1);
	obs_properties_add_int_slider(props, S_HEIGHT, obs_module_text("Height"), 40, 2000, 1);
	obs_properties_add_float_slider(props, S_MAG, obs_module_text("Magnification"), MAG_MIN, MAG_MAX, 0.05);
	obs_properties_add_float_slider(props, S_FISHEYE, obs_module_text("Fisheye"), 0.0, 1.0, 0.01);

	p = obs_properties_add_list(props, S_STYLE, obs_module_text("Style"), OBS_COMBO_TYPE_LIST,
				    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, obs_module_text("Style.Glass"), STYLE_GLASS);
	obs_property_list_add_int(p, obs_module_text("Style.Flat"), STYLE_FLAT);
	obs_property_set_modified_callback(p, style_changed);
	obs_properties_add_float_slider(props, S_BEZEL, obs_module_text("Bezel"), 0.0, 200.0, 1.0);
	obs_properties_add_float_slider(props, S_REFRACTION, obs_module_text("Refraction"), 0.0, 1.0, 0.01);
	obs_properties_add_float_slider(props, S_RIM, obs_module_text("Rim"), 0.0, 1.0, 0.01);

	obs_properties_add_float_slider(props, S_BORDER, obs_module_text("Border"), 0.0, 40.0, 0.5);
	obs_properties_add_color_alpha(props, S_BORDER_COLOR, obs_module_text("BorderColor"));
	obs_properties_add_float_slider(props, S_SHADOW, obs_module_text("Shadow"), 0.0, 1.0, 0.01);
	obs_properties_add_float_slider(props, S_SHADOW_SIZE, obs_module_text("ShadowSize"), 0.0, 200.0, 1.0);
	obs_properties_add_float_slider(props, S_SMOOTHING, obs_module_text("Smoothing"), 0.0, 1.0, 0.01);

	return props;
}

static void loupe_defaults(obs_data_t *settings)
{
	obs_data_set_default_bool(settings, S_VISIBLE, true);
	obs_data_set_default_bool(settings, S_GUIDES, true);
	obs_data_set_default_int(settings, S_FOLLOW, FOLLOW_MOUSE);
	obs_data_set_default_double(settings, S_FIXED_X, 50.0);
	obs_data_set_default_double(settings, S_FIXED_Y, 50.0);
	obs_data_set_default_int(settings, S_AREA, AREA_AUTO);
	obs_data_set_default_int(settings, S_AREA_X, 0);
	obs_data_set_default_int(settings, S_AREA_Y, 0);
	obs_data_set_default_int(settings, S_AREA_W, 1920);
	obs_data_set_default_int(settings, S_AREA_H, 1080);
	obs_data_set_default_bool(settings, S_HIDE_OUTSIDE, true);
	obs_data_set_default_int(settings, S_SHAPE, SHAPE_SQUIRCLE);
	obs_data_set_default_int(settings, S_WIDTH, 380);
	obs_data_set_default_int(settings, S_HEIGHT, 380);
	obs_data_set_default_double(settings, S_MAG, 2.0);
	obs_data_set_default_double(settings, S_FISHEYE, 0.0);
	obs_data_set_default_int(settings, S_STYLE, STYLE_GLASS);
	obs_data_set_default_double(settings, S_BEZEL, 28.0);
	obs_data_set_default_double(settings, S_REFRACTION, 0.8);
	obs_data_set_default_double(settings, S_RIM, 0.35);
	obs_data_set_default_double(settings, S_BORDER, 1.5);
	obs_data_set_default_int(settings, S_BORDER_COLOR, 0x66FFFFFF);
	obs_data_set_default_double(settings, S_SHADOW, 0.45);
	obs_data_set_default_double(settings, S_SHADOW_SIZE, 40.0);
	obs_data_set_default_double(settings, S_SMOOTHING, 0.25);
}

struct obs_source_info loupe_filter = {
	.id = "schnusky_loupe_filter",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_SRGB,
	.get_name = loupe_get_name,
	.create = loupe_create,
	.destroy = loupe_destroy,
	.update = loupe_update,
	.get_defaults = loupe_defaults,
	.get_properties = loupe_properties,
	.video_tick = loupe_tick,
	.video_render = loupe_render,
	.filter_add = loupe_filter_add,
	.filter_remove = loupe_filter_remove,
};
