/*
 * ptyxis-spawn-cwd.c
 *
 * Copyright 2023 Christian Hergert <chergert@redhat.com>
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

#include <gio/gio.h>

#include "ptyxis-spawn-cwd.h"
#include "ptyxis-util.h"

/* An explicit command gets a usable cwd regardless of profile policy.
 * Otherwise arg0 is the selected custom command or discovered shell, and
 * NULL means we're using the fallback shell.
 */
char *
ptyxis_spawn_dup_cwd (PtyxisPreserveDirectory policy,
                     const char             *directory_uri,
                     gboolean                explicit_command,
                     const char             *arg0)
{
  g_autoptr(GFile) directory = NULL;

  if (directory_uri == NULL)
    return NULL;

  directory = g_file_new_for_uri (directory_uri);

  if (explicit_command)
    {
      char *path = g_file_get_path (directory);

      if (path != NULL)
        return path;
    }

  switch (policy)
    {
    case PTYXIS_PRESERVE_DIRECTORY_NEVER:
      return NULL;

    case PTYXIS_PRESERVE_DIRECTORY_SAFE:
      /* TODO: Check for shells available in the container, not just on the host. */
      if (explicit_command || (arg0 != NULL && !ptyxis_is_shell (arg0)))
        return NULL;
      G_GNUC_FALLTHROUGH;

    case PTYXIS_PRESERVE_DIRECTORY_ALWAYS:
      /* GVFS can map non-native URIs to paths we can pass to the agent. */
      if (!g_file_is_native (directory) && directory_uri[0] == '/')
        return NULL;
      return g_file_get_path (directory);

    default:
      g_assert_not_reached ();
    }
}
