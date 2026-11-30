
dnl Copyright (c) 2009 - 2019 Thomas Schmitt
dnl Provided under the terms of the GNU General Public License version 2 or later.


AC_DEFUN_ONCE([LIBBURNIA_SET_FLAGS],
[
  AC_REQUIRE([AC_CANONICAL_HOST])
case $host_os in
freebsd* | netbsd*)
        LDFLAGS="$LDFLAGS -L/usr/local/lib"
        CPPFLAGS="$CPPFLAGS -I/usr/local/include"
        ;;
esac
])


dnl Prefer LLVM companion tools when the selected C compiler is Clang.
dnl This keeps static archives and Libtool's symbol/object inspection in the
dnl same toolchain family without overriding explicit AR/RANLIB/NM/etc.
dnl The linker is intentionally not selected here: some targets (notably
dnl Darwin arm64e) still require the platform linker for relocation support.
AC_DEFUN_ONCE([LIBISOFS_PREFER_LLVM_TOOLS],
[
  AC_REQUIRE([AC_PROG_CC])
  AC_REQUIRE([AC_CANONICAL_HOST])
  AC_CACHE_CHECK([whether the C compiler is Clang],
                 [libisofs_cv_c_compiler_is_clang],
    [AC_COMPILE_IFELSE(
       [AC_LANG_PROGRAM(
          [[#ifndef __clang__
#error not clang
#endif]],
          [[]])],
       [libisofs_cv_c_compiler_is_clang=yes],
       [libisofs_cv_c_compiler_is_clang=no])])

  AS_IF([test "x$libisofs_cv_c_compiler_is_clang" = xyes], [
    AC_CHECK_TOOLS([AR], [llvm-ar ar], [ar])
    AC_CHECK_TOOLS([RANLIB], [llvm-ranlib ranlib], [:])
    AC_CHECK_TOOLS([NM], [llvm-nm nm], [nm])
    AC_CHECK_TOOLS([OBJDUMP], [llvm-objdump objdump], [objdump])
    AC_CHECK_TOOLS([STRIP], [llvm-strip strip], [:])

    AS_CASE([$host_os],
      [darwin*], [
        AC_CHECK_TOOLS([DSYMUTIL], [llvm-dsymutil dsymutil], [:])
        AC_CHECK_TOOLS([LIPO], [llvm-lipo lipo], [:])
        AC_CHECK_TOOLS([OTOOL], [llvm-otool otool], [:])
      ])
  ])
])


AC_DEFUN_ONCE([LIBISOFS_TARGET_SHIZZLE],
[
  AC_REQUIRE([AC_CANONICAL_HOST])
  ARCH=""
  LIBBURNIA_PKGCONFDIR="$libdir"/pkgconfig

  AC_MSG_CHECKING([host operating system])

  LIBBURNIA_SUPP_ACL=none
  LIBBURNIA_SUPP_FATTR=none
  LIBBURNIA_LDCONFIG_CMD="echo 'No ldconfig run performed. If needed, configure manually for:'"
  case $host in
    *-*-linux*)
      ARCH=linux
      LIBBURN_ARCH_LIBS=
      LIBBURNIA_SUPP_ACL=libacl
      LIBBURNIA_SUPP_FATTR=xattr
      LIBBURNIA_LDCONFIG_CMD=ldconfig
      ;;
    *-*-freebsd*)
      ARCH=freebsd
      LIBBURNIA_SUPP_ACL=libacl
      LIBBURNIA_SUPP_FATTR=extattr
      LIBBURN_ARCH_LIBS=-lcam

      # This may later be overridden by configure --enable-libdir-pkgconfig.
      # Avoid a sed subprocess for a suffix rewrite that POSIX shell parameter
      # expansion can express without depending on a particular core utility.
      case "$libdir" in
        */lib) LIBBURNIA_PKGCONFDIR="${libdir%/lib}/libdata/pkgconfig" ;;
        *)     LIBBURNIA_PKGCONFDIR="$libdir/pkgconfig" ;;
      esac
      ;;
    *)
      ARCH=
      LIBBURN_ARCH_LIBS=
#      AC_ERROR([You are attempting to compile for an unsupported platform])
      ;;
  esac

  AC_MSG_RESULT([$ARCH])
])


dnl LIBBURNIA_CHECK_ICONV is by Thomas Schmitt, libburnia project
dnl It is based on gestures from:
dnl iconv.m4 serial AM7 (gettext-0.18)
dnl Copyright (C) 2000-2002, 2007-2009 Free Software Foundation, Inc.
dnl This file is free software; the Free Software Foundation
dnl gives unlimited permission to copy and/or distribute it,
dnl with or without modifications, as long as this notice is preserved.
dnl From Bruno Haible.
dnl
AC_DEFUN_ONCE([LIBBURNIA_CHECK_ICONV],
[
  AC_REQUIRE([AC_PROG_CC])

  AC_ARG_VAR([ICONV_LIBS], [Link flags for the selected iconv implementation])
  libburnia_save_LIBS="$LIBS"
  AC_MSG_CHECKING([for linkable iconv_open, iconv and iconv_close])
  libburnia_iconv_ok=no
  AS_IF([test "${ICONV_LIBS+set}" = set], [
    libburnia_iconv_candidates=explicit
  ], [
    AS_CASE([$host_os], [darwin*],
      [libburnia_iconv_candidates="separate builtin"],
      [libburnia_iconv_candidates="builtin separate"])
  ])
  for libburnia_iconv_candidate in $libburnia_iconv_candidates; do
    AS_CASE([$libburnia_iconv_candidate],
      [builtin], [ICONV_LIBS=],
      [separate], [ICONV_LIBS=-liconv])
    LIBS="$ICONV_LIBS $libburnia_save_LIBS"
    AC_LINK_IFELSE(
      [AC_LANG_PROGRAM(
        [[#include <stdlib.h>
#include <iconv.h>]],
        [[iconv_t cd = iconv_open("UTF-8", "UTF-8");
          if (cd == (iconv_t)-1) return 1;
          size_t result = iconv(cd, NULL, NULL, NULL, NULL);
          return iconv_close(cd) != 0 || result == (size_t)-1;]])],
      [libburnia_iconv_ok=yes; break])
  done
  LIBS="$libburnia_save_LIBS"
  AC_MSG_RESULT([$libburnia_iconv_ok (${ICONV_LIBS:-none})])
  AS_IF([test "x$libburnia_iconv_ok" != xyes],
    [AC_MSG_ERROR([iconv header/library link failed; check config.log, SDK, CPPFLAGS and ICONV_LIBS])])
  AC_SUBST([ICONV_LIBS])

  dnl Check for iconv(..., const char **inbuf, ...)
  AC_MSG_CHECKING([for const qualifier with iconv() ])
  AC_COMPILE_IFELSE(
    [AC_LANG_PROGRAM(
       [[#include <stdlib.h>
#include <iconv.h>
size_t iconv (iconv_t cd, char * *inbuf, size_t *inbytesleft,
              char * *outbuf, size_t *outbytesleft);]],
       [[]])],
    [libburnia_iconv_const=""],
    [libburnia_iconv_const="const"])
  AC_DEFINE_UNQUOTED([ICONV_CONST], [$libburnia_iconv_const])
  test -z "$libburnia_iconv_const" && libburnia_iconv_const="no"
  AC_MSG_RESULT([$libburnia_iconv_const])
])


dnl LIBBURNIA_ASSERT_ICONV is by Thomas Schmitt, libburnia project
dnl 
AC_DEFUN_ONCE([LIBBURNIA_ASSERT_ICONV],
[
  AC_REQUIRE([AC_PROG_CC])
  if test x$LIBISOFS_ASSUME_ICONV = x
  then
    dnl Check for the essential gestures of libisofs/util.c
    AC_MSG_CHECKING([for iconv() to be accessible now ])
    AC_LINK_IFELSE(
      [AC_LANG_PROGRAM(
         [[#include <stdlib.h>
#include <wchar.h>
#include <string.h>
#include <errno.h>
#include <ctype.h>
#include <stdio.h>
#include <limits.h>
#include <iconv.h>
#include <locale.h>
#include <langinfo.h>
#include <unistd.h>]],
         [[iconv_t cd = iconv_open("", "");
           iconv(cd, NULL, NULL, NULL, NULL);
           iconv_close(cd);]])],
      [iconv_test="yes"],
      [iconv_test="no"])
    AC_MSG_RESULT([$iconv_test])
    if test x$iconv_test = xno
    then
      echo >&2
      echo "Cannot get function iconv() to work. Configuration aborted." >&2
      echo "Check whether your system needs a separate libiconv installed." >&2
      echo "If it is installed but not found, try something like" >&2
      echo '  export LDFLAGS="$LDFLAGS -L/usr/local/lib"' >&2 
      echo '  export CPPFLAGS="$CPPFLAGS -I/usr/local/include"' >&2
      echo '  export LIBS="$LIBS -liconv"' >&2
      echo "You may override this test by exporting variable" >&2
      echo "  LIBISOFS_ASSUME_ICONV=yes" >&2
      echo >&2
      (exit 1); exit 1;
    fi
  fi
])


dnl LIBISOFS_ASSERT_VERS_LIBS is by Thomas Schmitt, libburnia project
dnl It tests whether -Wl,--version-script=... works with the compiler
AC_DEFUN_ONCE([LIBISOFS_ASSERT_VERS_LIBS],
[
  AC_REQUIRE([AC_PROG_CC])
    libburnia_save_LDFLAGS="$LDFLAGS"
    LDFLAGS="$LDFLAGS -Wl,--version-script=$srcdir/libisofs/libisofs.ver"
    AC_LINK_IFELSE(
        [AC_LANG_PROGRAM([[#include <stdio.h>]], [[printf("Hello\\n");]])],
        [vers_libs_test="yes"], [vers_libs_test="no"])
    if test x$vers_libs_test = xyes
    then
        LIBLDFLAGS="-Wl,--version-script=$srcdir/libisofs/libisofs.ver"
    fi
    LDFLAGS="$libburnia_save_LDFLAGS"
    AC_SUBST([LIBLDFLAGS])
])


dnl LIBBURNIA_SET_PKGCONFIG determines the install directory for the *.pc file.
dnl Important: Must be performed _after_ LIBISOFS_TARGET_SHIZZLE
dnl
AC_DEFUN_ONCE([LIBBURNIA_SET_PKGCONFIG],
[
  AC_REQUIRE([LIBISOFS_TARGET_SHIZZLE])
### for testing --enable-libdir-pkgconfig on Linux
### LIBBURNIA_PKGCONFDIR="$libdir"data/pkgconfig

if test "x$LIBBURNIA_PKGCONFDIR" = "x$libdir"/pkgconfig
then
  dummy=dummy
else
  AC_ARG_ENABLE([libdir-pkgconfig],
  [AS_HELP_STRING([--enable-libdir-pkgconfig],
                  [Install to $libdir/pkgconfig on any OS @<:@default=no@:>@])],
  [], [enable_libdir_pkgconfig=no])
  AC_MSG_CHECKING([for --enable-libdir-pkgconfig])
  if test "x$enable_libdir_pkgconfig" = xyes
  then
    LIBBURNIA_PKGCONFDIR="$libdir"/pkgconfig
  fi
  AC_MSG_RESULT([$enable_libdir_pkgconfig])
fi

libburnia_pkgconfig_override="no"
AC_ARG_ENABLE([pkgconfig-path],
[AS_HELP_STRING([--enable-pkgconfig-path=DIR],
                [Absolute path for libisofs pkg-config files])],
[libburnia_pkgconfig_override=yes], [enable_pkgconfig_path=none])
AC_MSG_CHECKING([for overridden pkgconfig directory path])
if test "x$enable_pkgconfig_path" = xno
then
  libburnia_pkgconfig_override="no"
fi
if test "x$enable_pkgconfig_path" = x -o "x$enable_pkgconfig_path" = xyes
then
  libburnia_pkgconfig_override="invalid argument"
fi
if test "x$libburnia_pkgconfig_override" = xyes
then
  LIBBURNIA_PKGCONFDIR="$enable_pkgconfig_path"
  AC_MSG_RESULT([$LIBBURNIA_PKGCONFDIR])
else
  AC_MSG_RESULT([$libburnia_pkgconfig_override])
fi
AC_SUBST([LIBBURNIA_PKGCONFDIR])

dnl For debugging only
### AC_MSG_RESULT([LIBBURNIA_PKGCONFDIR = $LIBBURNIA_PKGCONFDIR])
 
])

dnl LIBBURNIA_TRY_TIMEZONE is by Thomas Schmitt, libburnia project
dnl It tests whether the global variable exists and is suitable for
dnl integer arithmetics.
AC_DEFUN_ONCE([LIBBURNIA_TRY_TIMEZONE],
[
  AC_REQUIRE([AC_PROG_CC])
    AC_MSG_CHECKING([for timezone variable])
    AC_LINK_IFELSE(
        [AC_LANG_PROGRAM([[#include <time.h>]],
                         [[long int i = 1 - timezone; (void) i;]])],
        [LIBBURNIA_TIMEZONE="timezone"],
        [LIBBURNIA_TIMEZONE="0"])
    AC_MSG_RESULT([$LIBBURNIA_TIMEZONE])
])

