/* ptyxis-nsl.h
 *
 * Copyright 2026 Brian Ketelsen
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

/* Sent on the PTY by Igloo's guest wrapper just before it execs. */
#define PTYXIS_NSL_READY_TERMPROP "vte.ext.igloo.nsl-ready"

/* Machines see shared host trees under this prefix. */
#define PTYXIS_NSL_HOST_PREFIX "/mnt/host"

/* Where systemd exports its units on the session bus */
#define PTYXIS_NSL_SYSTEMD_UNIT_PREFIX "/org/freedesktop/systemd1/unit/"

typedef struct _PtyxisNslMachine
{
  char     *name;
  char     *state;
  char     *image;
  char     *tier;
  gboolean  is_default;
} PtyxisNslMachine;

typedef struct _PtyxisNslVm
{
  char     *name;
  char     *role;
  char     *state;
  gint64    data_disk_gib;
} PtyxisNslVm;

typedef struct _PtyxisNslImage
{
  char     **selectors;
  char      *build;
  char      *manifest;
  gboolean   cached;
} PtyxisNslImage;

typedef struct _PtyxisNslSetting
{
  char   *key;
  char   *value;
  char   *source;
  char   *unit;
  gint64  min;
  gint64  max;
  guint   has_range : 1;
} PtyxisNslSetting;

void       ptyxis_nsl_machine_free         (PtyxisNslMachine  *machine);
void       ptyxis_nsl_vm_free              (PtyxisNslVm       *vm);
void       ptyxis_nsl_image_free           (PtyxisNslImage    *image);
void       ptyxis_nsl_setting_free         (PtyxisNslSetting  *setting);
char      *ptyxis_nsl_find_program         (void);
char      *ptyxis_nsl_dup_home             (void);
gboolean   ptyxis_nsl_is_valid_name        (const char        *name);
gboolean   ptyxis_nsl_is_vm_unit_path      (const char        *object_path);
gboolean   ptyxis_nsl_vm_unit_stopped      (const char        *previous_state,
                                            const char        *active_state);
gboolean   ptyxis_nsl_unit_states_update   (GHashTable        *states,
                                            const char        *object_path,
                                            const char        *active_state);
gboolean   ptyxis_nsl_unit_states_seed     (GHashTable        *states,
                                            const char        *object_path,
                                            const char        *active_state);
GPtrArray *ptyxis_nsl_parse_machines       (const char        *json,
                                            GError           **error);
GPtrArray *ptyxis_nsl_parse_vms            (const char        *json,
                                            GError           **error);
GPtrArray *ptyxis_nsl_parse_images         (const char        *json,
                                            GError           **error);
GPtrArray *ptyxis_nsl_parse_config         (const char        *json,
                                            char             **path,
                                            GError           **error);
char      *ptyxis_nsl_error_message        (const char        *output,
                                            const char        *fallback);
char      *ptyxis_nsl_translate_directory  (const char        *directory);
char      *ptyxis_nsl_translate_uri        (const char        *uri);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (PtyxisNslMachine, ptyxis_nsl_machine_free)
G_DEFINE_AUTOPTR_CLEANUP_FUNC (PtyxisNslVm, ptyxis_nsl_vm_free)
G_DEFINE_AUTOPTR_CLEANUP_FUNC (PtyxisNslImage, ptyxis_nsl_image_free)
G_DEFINE_AUTOPTR_CLEANUP_FUNC (PtyxisNslSetting, ptyxis_nsl_setting_free)

G_END_DECLS
