/* test-machine-util.c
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

#include "config.h"

#include <string.h>

#include "ptyxis-machine-util.h"

#define RUNTIME_DIR "/run/user/1000"

static void
test_split_document_path (void)
{
  struct {
    const char *path;
    const char *docid;
    const char *remainder;
  } cases[] = {
    { "/run/user/1000/doc/abc/x.tar", "abc", "x.tar" },
    { "/run/user/1000/doc/abc/dir/sub/f", "abc", "dir/sub/f" },
    { "/run/user/1000/doc/2d4e3d7/dev-export.tar", "2d4e3d7", "dev-export.tar" },
  };
  const char *no_match[] = {
    /* Another folder, a folder that only starts the same, and no document */
    "/var/tmp/x.tar",
    "/run/user/1000/docs/x.tar",
    "/run/user/1000/document/abc/x.tar",
    "/run/user/1000",
    "/run/user/1000/doc",
    /* An empty document ID and an empty rest */
    "/run/user/1000/doc/",
    "/run/user/1000/doc//x.tar",
    "/run/user/1000/doc/abc",
    "/run/user/1000/doc/abc/",
  };

  for (guint i = 0; i < G_N_ELEMENTS (cases); i++)
    {
      g_autofree char *remainder = NULL;
      g_autofree char *docid = NULL;

      docid = ptyxis_machine_split_document_path (cases[i].path, RUNTIME_DIR, &remainder);
      g_assert_cmpstr (docid, ==, cases[i].docid);
      g_assert_cmpstr (remainder, ==, cases[i].remainder);
    }

  for (guint i = 0; i < G_N_ELEMENTS (no_match); i++)
    {
      g_autofree char *remainder = NULL;
      g_autofree char *docid = NULL;

      docid = ptyxis_machine_split_document_path (no_match[i], RUNTIME_DIR, &remainder);
      g_assert_null (docid);
      g_assert_null (remainder);
    }

  /* A different runtime directory is not the document portal */
  {
    g_autofree char *remainder = NULL;
    g_autofree char *docid = NULL;

    docid = ptyxis_machine_split_document_path ("/run/user/1000/doc/abc/x.tar",
                                                "/run/user/1001",
                                                &remainder);
    g_assert_null (docid);
    g_assert_null (remainder);
  }

  /* The remainder is optional */
  {
    g_autofree char *docid = NULL;

    docid = ptyxis_machine_split_document_path ("/run/user/1000/doc/abc/x.tar", RUNTIME_DIR, NULL);
    g_assert_cmpstr (docid, ==, "abc");
  }
}

static void
test_compose_host_path (void)
{
  struct {
    const char *host_document_path;
    const char *remainder;
    const char *expected;
  } cases[] = {
    { "/var/tmp/x.tar", "x.tar", "/var/tmp/x.tar" },
    { "/srv/dir", "dir/sub/f", "/srv/dir/sub/f" },
    { "/var/tmp/dev-export.tar", "dev-export.tar", "/var/tmp/dev-export.tar" },
  };

  for (guint i = 0; i < G_N_ELEMENTS (cases); i++)
    {
      g_autofree char *path = NULL;

      path = ptyxis_machine_compose_host_path (cases[i].host_document_path, cases[i].remainder);
      g_assert_cmpstr (path, ==, cases[i].expected);
    }

  /* Without a remainder the document is the file */
  {
    g_autofree char *path = ptyxis_machine_compose_host_path ("/var/tmp/x.tar", NULL);

    g_assert_cmpstr (path, ==, "/var/tmp/x.tar");
  }
}

static void
test_export_file_name (void)
{
  g_autoptr(GDateTime) now = g_date_time_new_local (2026, 11, 2, 9, 30, 0);
  g_autofree char *file_name = NULL;

  g_assert_nonnull (now);

  file_name = ptyxis_machine_export_file_name ("dev", now);
  g_assert_cmpstr (file_name, ==, "dev-2026-11-02.tar");
}

static void
test_suggest_import_name (void)
{
  g_autofree char *name = NULL;

  /* An exported file names the machine */
  name = ptyxis_machine_suggest_import_name ("/b/dev-2026-09-28.tar", NULL);
  g_assert_cmpstr (name, ==, "dev");
  g_clear_pointer (&name, g_free);

  /* The suffix and the case do not matter */
  name = ptyxis_machine_suggest_import_name ("Dev Box.TAR", NULL);
  g_assert_cmpstr (name, ==, "dev-box");
  g_clear_pointer (&name, g_free);

  name = ptyxis_machine_suggest_import_name ("/var/tmp/x.tar", NULL);
  g_assert_cmpstr (name, ==, "x");
  g_clear_pointer (&name, g_free);

  /* A name in use gets a number */
  {
    const char *existing[] = { "dev", NULL };

    name = ptyxis_machine_suggest_import_name ("/b/dev-2026-09-28.tar", existing);
    g_assert_cmpstr (name, ==, "dev-2");
    g_clear_pointer (&name, g_free);
  }

  /* A name that cannot be a machine name still gives a valid one */
  name = ptyxis_machine_suggest_import_name ("123.tar", NULL);
  g_assert_nonnull (name);
  g_assert_true (ptyxis_machine_is_valid_name (name));
  g_assert_true (g_str_has_prefix (name, "machine"));
  g_clear_pointer (&name, g_free);

  /* The result is always a valid name */
  {
    const char *files[] = {
      "/b/dev.tar",
      "Trixie 13.tar",
      "/b/2026-09-28.tar",
      "/b/.tar",
      "/b/x",
      "/b/debian-trixie-x86-64-r4-2026-09-28.tar",
    };
    const char *taken[] = { "dev", "trixie-13", "debian-trixie-x86-64-r4", NULL };

    for (guint i = 0; i < G_N_ELEMENTS (files); i++)
      {
        g_autofree char *suggested = ptyxis_machine_suggest_import_name (files[i], taken);

        g_assert_nonnull (suggested);
        g_assert_true (ptyxis_machine_is_valid_name (suggested));
        g_assert_false (g_strv_contains (taken, suggested));
      }
  }
}

static void
test_logs_argv (void)
{
  const char *names[] = { NULL, "dev", "name with spaces", "-leading" };

  for (guint i = 0; i < G_N_ELEMENTS (names); i++)
    {
      g_auto(GStrv) argv = ptyxis_machine_logs_argv ("/host/bin/nsl", names[i]);

      g_assert_cmpuint (g_strv_length (argv), ==, names[i] ? 3 : 2);
      g_assert_cmpstr (argv[0], ==, "/host/bin/nsl");
      g_assert_cmpstr (argv[1], ==, "logs");
      g_assert_cmpstr (argv[2], ==, names[i]);
    }
}

static void
test_recover_argv (void)
{
  const char *names[] = { NULL, "dev", "name with spaces", "-leading" };

  for (guint i = 0; i < G_N_ELEMENTS (names); i++)
    {
      g_auto(GStrv) argv = ptyxis_machine_recover_argv ("/host/bin/nsl", names[i]);

      g_assert_cmpuint (g_strv_length (argv), ==, names[i] ? 3 : 2);
      g_assert_cmpstr (argv[0], ==, "/host/bin/nsl");
      g_assert_cmpstr (argv[1], ==, "recover");
      g_assert_cmpstr (argv[2], ==, names[i]);
    }
}

static void
test_can_recover (void)
{
  struct {
    const char *tier;
    const char *state;
    gboolean expected;
  } cases[] = {
    { "isolated", "running", TRUE },
    { "isolated", "stopped", TRUE },
    { "isolated", "starting", TRUE },
    { "isolated", NULL, TRUE },
    { "shared", "running", FALSE },
    { "shared", "stopped", FALSE },
    { "isolated", "incomplete", FALSE },
    { "isolated", "removing", FALSE },
    { NULL, "running", FALSE },
    { NULL, NULL, FALSE },
  };

  for (guint i = 0; i < G_N_ELEMENTS (cases); i++)
    g_assert_cmpint (ptyxis_machine_can_recover (cases[i].tier, cases[i].state), ==, cases[i].expected);
}

static void
test_remove_argv (void)
{
  const char *names[] = { "dev", "-leading" };
  const char *stop_states[] = { NULL, "running", "stopped", "starting", "stopping", "" };
  const char *no_stop_states[] = { "removing", "incomplete" };

  for (guint n = 0; n < G_N_ELEMENTS (names); n++)
    {
      for (guint i = 0; i < G_N_ELEMENTS (stop_states); i++)
        {
          g_auto(GStrv) argv = ptyxis_machine_remove_argv ("/host/bin/nsl", names[n], stop_states[i]);

          g_assert_cmpuint (g_strv_length (argv), ==, 5);
          g_assert_cmpstr (argv[0], ==, "/bin/sh");
          g_assert_cmpstr (argv[1], ==, "-c");
          g_assert_cmpstr (argv[2], ==, "\"$0\" stop \"$1\" && exec \"$0\" remove \"$1\" --yes");
          g_assert_cmpstr (argv[3], ==, "/host/bin/nsl");
          g_assert_cmpstr (argv[4], ==, names[n]);
        }

      for (guint i = 0; i < G_N_ELEMENTS (no_stop_states); i++)
        {
          g_auto(GStrv) argv = ptyxis_machine_remove_argv ("/host/bin/nsl", names[n], no_stop_states[i]);

          g_assert_cmpuint (g_strv_length (argv), ==, 4);
          g_assert_cmpstr (argv[0], ==, "/host/bin/nsl");
          g_assert_cmpstr (argv[1], ==, "remove");
          g_assert_cmpstr (argv[2], ==, names[n]);
          g_assert_cmpstr (argv[3], ==, "--yes");
        }
    }
}

static void
test_remove_needs_stop (void)
{
  struct {
    const char *state;
    gboolean expected;
  } cases[] = {
    { NULL, TRUE },
    { "running", TRUE },
    { "stopped", TRUE },
    { "starting", TRUE },
    { "stopping", TRUE },
    { "", TRUE },
    { "removing", FALSE },
    { "incomplete", FALSE },
  };

  for (guint i = 0; i < G_N_ELEMENTS (cases); i++)
    g_assert_cmpint (ptyxis_machine_remove_needs_stop (cases[i].state), ==, cases[i].expected);
}

static void
test_resize_argv (void)
{
  const char *names[] = { "sandbox", "dev-box-2" };

  /* The shared VM is named by no argument at all */
  {
    g_auto(GStrv) argv = ptyxis_machine_resize_argv ("/host/bin/nsl", NULL, 256);

    g_assert_cmpuint (g_strv_length (argv), ==, 4);
    g_assert_cmpstr (argv[0], ==, "/host/bin/nsl");
    g_assert_cmpstr (argv[1], ==, "resize");
    g_assert_cmpstr (argv[2], ==, "--disk");
    g_assert_cmpstr (argv[3], ==, "256");
    g_assert_null (argv[4]);
  }

  for (guint i = 0; i < G_N_ELEMENTS (names); i++)
    {
      g_auto(GStrv) argv = ptyxis_machine_resize_argv ("/host/bin/nsl", names[i], 4096);

      g_assert_cmpuint (g_strv_length (argv), ==, 5);
      g_assert_cmpstr (argv[0], ==, "/host/bin/nsl");
      g_assert_cmpstr (argv[1], ==, "resize");
      g_assert_cmpstr (argv[2], ==, names[i]);
      g_assert_cmpstr (argv[3], ==, "--disk");
      g_assert_cmpstr (argv[4], ==, "4096");
      g_assert_null (argv[5]);
    }

  /* A name or a size nsl does not accept gives no command */
  {
    g_auto(GStrv) argv = ptyxis_machine_resize_argv ("/host/bin/nsl", "-x", 256);
    g_assert_null (argv);
  }

  {
    g_auto(GStrv) argv = ptyxis_machine_resize_argv ("/host/bin/nsl", "Bad", 256);
    g_assert_null (argv);
  }

  {
    g_auto(GStrv) argv = ptyxis_machine_resize_argv (NULL, NULL, 256);
    g_assert_null (argv);
  }

  {
    gint64 sizes[] = { 0, -1, 4097 };
    guint i;
    g_auto(GStrv) argv = NULL;

    for (i = 0; i < G_N_ELEMENTS (sizes); i++)
      {
        g_clear_pointer (&argv, g_strfreev);
        argv = ptyxis_machine_resize_argv ("/host/bin/nsl", NULL, sizes[i]);
        g_assert_null (argv);
      }
  }
}

static void
test_vm_stop_args (void)
{
  g_auto(GStrv) argv = NULL;

  /* The shared VM is stopped together with every machine and VM */
  argv = ptyxis_machine_vm_stop_args (NULL);
  g_assert_cmpuint (g_strv_length (argv), ==, 1);
  g_assert_cmpstr (argv[0], ==, "shutdown");
  g_clear_pointer (&argv, g_strfreev);

  argv = ptyxis_machine_vm_stop_args ("sandbox");
  g_assert_cmpuint (g_strv_length (argv), ==, 2);
  g_assert_cmpstr (argv[0], ==, "stop");
  g_assert_cmpstr (argv[1], ==, "sandbox");
  g_clear_pointer (&argv, g_strfreev);

  /* A name nsl would reject is never an argument */
  g_assert_null (ptyxis_machine_vm_stop_args ("-x"));
  g_assert_null (ptyxis_machine_vm_stop_args ("Bad"));
  g_assert_null (ptyxis_machine_vm_stop_args (""));
}

static void
test_vm_needs_stop (void)
{
  struct {
    const char *state;
    gboolean expected;
  } cases[] = {
    { NULL, TRUE },
    { "", TRUE },
    { "running", TRUE },
    { "stopping", TRUE },
    { "starting", TRUE },
    { "stopped", FALSE },
    { "failed", FALSE },
  };

  for (guint i = 0; i < G_N_ELEMENTS (cases); i++)
    g_assert_cmpint (ptyxis_machine_vm_needs_stop (cases[i].state), ==, cases[i].expected);
}

static void
test_can_resize (void)
{
  struct {
    const char *tier;
    const char *state;
    gint64      data_disk_gib;
    gboolean    expected;
  } cases[] = {
    { "isolated", "stopped", 32, TRUE },
    { "isolated", "running", 32, TRUE },
    { "isolated", NULL, 32, TRUE },
    { "shared", "stopped", 32, FALSE },
    { NULL, "stopped", 32, FALSE },
    { "isolated", "stopped", 4096, FALSE },
    { "isolated", "stopped", 0, FALSE },
    { "isolated", "incomplete", 32, FALSE },
    { "isolated", "removing", 32, FALSE },
  };

  for (guint i = 0; i < G_N_ELEMENTS (cases); i++)
    g_assert_cmpint (ptyxis_machine_can_resize (cases[i].tier, cases[i].state, cases[i].data_disk_gib), ==, cases[i].expected);
}

static void
test_disk_can_grow (void)
{
  struct {
    gint64   data_disk_gib;
    gboolean expected;
  } cases[] = {
    { 0, FALSE },
    { -1, FALSE },
    { 1, TRUE },
    { 128, TRUE },
    { 4095, TRUE },
    { 4096, FALSE },
    { 5000, FALSE },
  };

  for (guint i = 0; i < G_N_ELEMENTS (cases); i++)
    g_assert_cmpint (ptyxis_machine_disk_can_grow (cases[i].data_disk_gib), ==, cases[i].expected);
}

static void
test_is_valid_disk_size (void)
{
  struct {
    gint64   current;
    gint64   target;
    gboolean expected;
  } cases[] = {
    { 128, 256, TRUE },
    { 128, 4096, TRUE },
    { 128, 129, TRUE },
    /* nsl never shrinks a disk */
    { 128, 128, FALSE },
    { 128, 64, FALSE },
    { 128, 4097, FALSE },
    { 0, 128, FALSE },
    { -1, 128, FALSE },
  };

  for (guint i = 0; i < G_N_ELEMENTS (cases); i++)
    g_assert_cmpint (ptyxis_machine_is_valid_disk_size (cases[i].current, cases[i].target), ==, cases[i].expected);
}

static void
test_suggest_disk_size (void)
{
  struct {
    gint64 current;
    gint64 expected;
  } cases[] = {
    { 0, 0 },
    { -1, 0 },
    { 32, 64 },
    { 128, 256 },
    { 2048, 4096 },
    { 3000, 4096 },
    { 4095, 4096 },
  };

  for (guint i = 0; i < G_N_ELEMENTS (cases); i++)
    g_assert_cmpint (ptyxis_machine_suggest_disk_size (cases[i].current), ==, cases[i].expected);
}

static void
test_describe_image (void)
{
  struct {
    const char *build;
    const char *expected;
  } cases[] = {
    { NULL, "Imported" },
    { "", "Imported" },
    { "nsl-machine-", "" },
    { "nsl-machine--x86-64-r4", "" },
    { "nsl-machine--foo", " foo" },
    { "ubuntu:24.04", "ubuntu:24.04" },
    { "nsl-machine-fedora-x86-64-r4", "Fedora" },
    { "nsl-machine-debian-trixie-x86-64-r4", "Debian trixie" },
    { "nsl-machine-debian--x86-64-r4", "Debian " },
    { "nsl-machine-debian-", "Debian " },
    { "nsl-machine-debian-trixie-bookworm-x86-64-r4", "Debian trixie-bookworm" },
    { "nsl-machine-opensuse-tumbleweed-x86-64-r5", "openSUSE Tumbleweed" },
    { "nsl-machine-opensuse-16.0-x86-64-r2", "openSUSE Leap 16.0" },
  };

  for (guint i = 0; i < G_N_ELEMENTS (cases); i++)
    {
      g_autofree char *actual = NULL;

      actual = ptyxis_machine_describe_image (cases[i].build);
      g_assert_cmpstr (actual, ==, cases[i].expected);
    }
}

static void
test_describe_selectors (void)
{
  struct {
    const char *selectors[3];
    const char *expected;
  } cases[] = {
    { { "opensuse:tumbleweed", "opensuse-tumbleweed:rolling", NULL },
      "openSUSE Tumbleweed (opensuse-tumbleweed:rolling)" },
    { { "opensuse:16.0", "opensuse-leap:16.0", NULL },
      "openSUSE Leap 16.0 (opensuse-leap:16.0)" },
    { { "opensuse-leap:16.0", NULL, NULL }, "openSUSE Leap 16.0" },
    { { "opensuse-tumbleweed:rolling", NULL, NULL }, "openSUSE Tumbleweed" },
    { { "debian:trixie", "debian:13", NULL }, "Debian trixie (debian:13)" },
    { { "", "other", NULL }, "" },
  };

  for (guint i = 0; i < G_N_ELEMENTS (cases); i++)
    {
      g_autofree char *actual = NULL;

      actual = ptyxis_machine_describe_selectors (cases[i].selectors);
      g_assert_cmpstr (actual, ==, cases[i].expected);
    }
}

static void
test_requests (void)
{
  PtyxisMachineRequests requests = { 0 };
  guint first;
  guint second;

  /* 0 means no request ever began */
  g_assert_false (ptyxis_machine_requests_is_current (&requests, 0));

  first = ptyxis_machine_requests_begin (&requests);
  g_assert_cmpuint (first, >, 0);
  g_assert_true (ptyxis_machine_requests_is_current (&requests, first));

  /* A second request replaces the first: only its answers count */
  second = ptyxis_machine_requests_begin (&requests);
  g_assert_cmpuint (second, >, first);
  g_assert_true (ptyxis_machine_requests_is_current (&requests, second));
  g_assert_false (ptyxis_machine_requests_is_current (&requests, first));
  g_assert_false (ptyxis_machine_requests_is_current (&requests, 0));
}

int
main (int argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);

  g_test_add_func ("/Ptyxis/MachineUtil/split-document-path", test_split_document_path);
  g_test_add_func ("/Ptyxis/MachineUtil/compose-host-path", test_compose_host_path);
  g_test_add_func ("/Ptyxis/MachineUtil/export-file-name", test_export_file_name);
  g_test_add_func ("/Ptyxis/MachineUtil/suggest-import-name", test_suggest_import_name);
  g_test_add_func ("/Ptyxis/MachineUtil/describe-image", test_describe_image);
  g_test_add_func ("/Ptyxis/MachineUtil/describe-selectors", test_describe_selectors);

  g_test_add_func ("/Ptyxis/MachineUtil/logs-argv", test_logs_argv);
  g_test_add_func ("/Ptyxis/MachineUtil/recover-argv", test_recover_argv);
  g_test_add_func ("/Ptyxis/MachineUtil/can-recover", test_can_recover);
  g_test_add_func ("/Ptyxis/MachineUtil/remove-argv", test_remove_argv);
  g_test_add_func ("/Ptyxis/MachineUtil/remove-needs-stop", test_remove_needs_stop);

  g_test_add_func ("/Ptyxis/MachineUtil/resize-argv", test_resize_argv);
  g_test_add_func ("/Ptyxis/MachineUtil/vm-stop-args", test_vm_stop_args);
  g_test_add_func ("/Ptyxis/MachineUtil/vm-needs-stop", test_vm_needs_stop);
  g_test_add_func ("/Ptyxis/MachineUtil/can-resize", test_can_resize);
  g_test_add_func ("/Ptyxis/MachineUtil/disk-can-grow", test_disk_can_grow);
  g_test_add_func ("/Ptyxis/MachineUtil/is-valid-disk-size", test_is_valid_disk_size);
  g_test_add_func ("/Ptyxis/MachineUtil/suggest-disk-size", test_suggest_disk_size);
  g_test_add_func ("/Ptyxis/MachineUtil/requests", test_requests);

  return g_test_run ();
}
