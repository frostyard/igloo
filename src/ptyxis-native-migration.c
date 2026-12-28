/* ptyxis-native-migration.c
 *
 * Copyright 2026 Frostyard contributors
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

#include "config.h"
#include "ptyxis-native-migration.h"

#include <dconf/dconf.h>
#include <errno.h>
#include <fcntl.h>
#include <glib/gstdio.h>
#include <sys/file.h>
#include <unistd.h>

#define OLD_ID "org.gnome.Ptyxis"
#define OLD_PATH "/org/gnome/Ptyxis/"
#define IMPORTED APP_SCHEMA_PATH "imported-native-ptyxis"
#define PALETTES "palettes"

static GVariant *
read_user_value (DConfClient *client,
                 const char  *prefix,
                 const char  *key)
{
  g_autofree char *path = g_strconcat (prefix, key, NULL);

  return dconf_client_read_full (client, path, DCONF_READ_USER_VALUE, NULL);
}

static gboolean
has_user_value (DConfClient *client,
                const char  *prefix,
                const char  *key)
{
  g_autoptr(GVariant) value = read_user_value (client, prefix, key);

  return value != NULL;
}

static void
queue_value (DConfClient       *client,
             DConfChangeset    *changes,
             GSettingsSchema  *schema,
             const char       *prefix,
             const char       *key,
             GVariant         *value)
{
  g_autoptr(GVariant) owned = value != NULL ? g_variant_ref_sink (value) : NULL;
  g_autofree char *path = g_strconcat (prefix, key, NULL);
  g_autoptr(GSettingsSchemaKey) spec = g_settings_schema_get_key (schema, key);

  if (owned != NULL &&
      g_variant_is_of_type (owned, g_settings_schema_key_get_value_type (spec)) &&
      g_settings_schema_key_range_check (spec, owned) &&
      !has_user_value (client, prefix, key) &&
      dconf_client_is_writable (client, path))
    dconf_changeset_set (changes, path, owned);
}

static void
queue_settings (DConfClient      *client,
                DConfChangeset   *changes,
                GSettingsSchema *schema,
                const char      *old_prefix,
                const char      *new_prefix,
                gboolean         root)
{
  g_auto(GStrv) keys = g_settings_schema_list_keys (schema);
  gboolean keep_font = root && (has_user_value (client, new_prefix, "font-name") ||
                                has_user_value (client, new_prefix, "use-system-font"));

  for (guint i = 0; keys[i] != NULL; i++)
    {
      const char *key = keys[i];
      g_autoptr(GVariant) value = NULL;

      if (root && (g_str_equal (key, "profile-uuids") ||
                   g_str_equal (key, "default-profile-uuid")))
        continue;

      if (keep_font && (g_str_equal (key, "font-name") ||
                        g_str_equal (key, "use-system-font")))
        continue;

      value = read_user_value (client, old_prefix, key);
      queue_value (client, changes, schema, new_prefix, key, value);
    }
}

static void
queue_profiles (DConfClient      *client,
                DConfChangeset   *changes,
                GSettingsSchema *root,
                GSettingsSchema *profile)
{
  g_autoptr(GVariant) uuids = NULL;
  g_autoptr(GVariant) default_uuid = NULL;
  g_autoptr(GPtrArray) valid = g_ptr_array_new ();
  GVariantIter iter;
  const char *uuid;

  /* These keys form a unit. An explicitly empty list is also a choice. */
  if (has_user_value (client, APP_SCHEMA_PATH, "profile-uuids") ||
      has_user_value (client, APP_SCHEMA_PATH, "default-profile-uuid") ||
      !dconf_client_is_writable (client, APP_SCHEMA_PATH "profile-uuids") ||
      !dconf_client_is_writable (client, APP_SCHEMA_PATH "default-profile-uuid"))
    return;

  uuids = read_user_value (client, OLD_PATH, "profile-uuids");
  if (uuids == NULL || !g_variant_is_of_type (uuids, G_VARIANT_TYPE_STRING_ARRAY))
    return;

  g_variant_iter_init (&iter, uuids);
  while (g_variant_iter_next (&iter, "&s", &uuid))
    {
      g_autofree char *source = NULL;
      g_autofree char *dest = NULL;

      /* Ptyxis uses g_dbus_generate_guid(), i.e. 32 hex digits, for profiles. */
      if (!g_dbus_is_guid (uuid) && !g_uuid_string_is_valid (uuid))
        continue;
      if (g_ptr_array_find_with_equal_func (valid, uuid, g_str_equal, NULL))
        continue;

      g_ptr_array_add (valid, (gpointer)uuid);
      source = g_strconcat (OLD_PATH "Profiles/", uuid, "/", NULL);
      dest = g_strconcat (APP_SCHEMA_PATH "Profiles/", uuid, "/", NULL);
      queue_settings (client, changes, profile, source, dest, FALSE);
    }

  if (valid->len == 0)
    return;

  queue_value (client, changes, root, APP_SCHEMA_PATH, "profile-uuids",
               g_variant_new_strv ((const char * const *)valid->pdata, valid->len));
  default_uuid = read_user_value (client, OLD_PATH, "default-profile-uuid");
  if (default_uuid != NULL && g_variant_is_of_type (default_uuid, G_VARIANT_TYPE_STRING) &&
      g_ptr_array_find_with_equal_func (valid, g_variant_get_string (default_uuid, NULL),
                                       g_str_equal, NULL))
    queue_value (client, changes, root, APP_SCHEMA_PATH, "default-profile-uuid", default_uuid);
}

/* Palettes are best effort: an unreadable file must not block settings or
 * any of the other palettes. Existing destination files are never replaced. */
static gboolean
copy_palettes (void)
{
  g_autoptr(GFile) source = g_file_new_build_filename (g_get_user_data_dir (), OLD_ID, PALETTES, NULL);
  g_autoptr(GFile) dest = g_file_new_build_filename (g_get_user_data_dir (), APP_ID, PALETTES, NULL);
  g_autoptr(GError) error = NULL;
  g_autoptr(GFileEnumerator) files = NULL;
  gboolean found = FALSE;

  files = g_file_enumerate_children (source, "standard::name,standard::type",
                                     G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, NULL, &error);
  if (files == NULL)
    {
      if (!g_error_matches (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND))
        g_warning ("Could not list Ptyxis palettes: %s", error->message);
      return FALSE;
    }

  for (;;)
    {
      GFileInfo *info;
      GFile *input;
      const char *name;
      g_autoptr(GFile) output = NULL;
      g_autoptr(GError) copy_error = NULL;

      if (!g_file_enumerator_iterate (files, &info, &input, NULL, &error))
        {
          g_warning ("Could not list Ptyxis palettes: %s", error->message);
          break;
        }
      if (info == NULL)
        break;

      name = g_file_info_get_name (info);
      if (!g_str_has_suffix (name, ".palette"))
        continue;
      if (g_file_info_get_file_type (info) != G_FILE_TYPE_REGULAR)
        {
          g_warning ("Skipping Ptyxis palette %s: not a regular file", name);
          continue;
        }

      if (!found && g_mkdir_with_parents (g_file_peek_path (dest), 0700) < 0)
        {
          g_warning ("Could not create the Igloo palettes directory: %s", g_strerror (errno));
          break;
        }

      found = TRUE;
      output = g_file_get_child (dest, name);
      if (!g_file_copy (input, output, G_FILE_COPY_NOFOLLOW_SYMLINKS,
                        NULL, NULL, NULL, &copy_error) &&
          !g_error_matches (copy_error, G_IO_ERROR, G_IO_ERROR_EXISTS))
        g_warning ("Could not copy Ptyxis palette %s: %s", name, copy_error->message);
    }

  return found;
}

static void
migrate (void)
{
  GSettingsSchemaSource *schemas = g_settings_schema_source_get_default ();
  g_autoptr(GSettingsSchema) root = NULL;
  g_autoptr(GSettingsSchema) profile = NULL;
  g_autoptr(GSettingsSchema) shortcuts = NULL;
  g_autoptr(DConfClient) client = dconf_client_new ();
  g_autoptr(DConfChangeset) changes = dconf_changeset_new ();
  g_autoptr(GError) error = NULL;

  if (has_user_value (client, APP_SCHEMA_PATH, "imported-native-ptyxis"))
    return;

  if (schemas == NULL ||
      (root = g_settings_schema_source_lookup (schemas, APP_SCHEMA_ID, TRUE)) == NULL ||
      (profile = g_settings_schema_source_lookup (schemas, APP_SCHEMA_PROFILE_ID, TRUE)) == NULL ||
      (shortcuts = g_settings_schema_source_lookup (schemas, APP_SCHEMA_SHORTCUTS_ID, TRUE)) == NULL)
    return;

  /* Read the legacy dconf paths directly: no old program or schema required.
   * Commit the validated settings and completion marker as one dconf change. */
  queue_settings (client, changes, root, OLD_PATH, APP_SCHEMA_PATH, TRUE);
  queue_settings (client, changes, shortcuts, OLD_PATH "Shortcuts/", APP_SCHEMA_SHORTCUTS_PATH, FALSE);
  queue_profiles (client, changes, root, profile);

  if (copy_palettes () || !dconf_changeset_is_empty (changes))
    {
      dconf_changeset_set (changes, IMPORTED, g_variant_new_boolean (TRUE));
      if (!dconf_client_change_sync (client, changes, NULL, NULL, &error))
        g_warning ("Could not copy Ptyxis settings: %s", error->message);
    }
}

void
ptyxis_native_migrate (void)
{
  const char *backend = g_getenv ("GSETTINGS_BACKEND");
  g_autofree char *lock = g_build_filename (g_get_user_runtime_dir (), APP_ID ".native-import.lock", NULL);
  int fd;
  int result;

  if (backend != NULL && !g_str_equal (backend, "dconf"))
    return;

  /* Several launchers may enter main() at once, before GApplication registers.
   * Serialize the import before any of them can initialize settings. */
  fd = g_open (lock, O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
  if (fd < 0)
    return;

  do
    result = flock (fd, LOCK_EX);
  while (result < 0 && errno == EINTR);

  if (result == 0)
    migrate ();

  close (fd);
}
