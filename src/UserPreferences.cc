/*
    This file is part of GNU APL, a free implementation of the
    ISO/IEC Standard 13751, "Programming Language APL, Extended"

    Copyright © 2008-2026  Dr. Jürgen Sauermann

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

/** @file **/

#include <algorithm>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>

#include "Bif_F12_RHO.hh"
#include "Bif_OPER2_INNER.hh"
#include "Bif_OPER2_OUTER.hh"
#include "Common.hh"
#include "IO_Files.hh"
#include "InputFile.hh"
#include "LibPaths.hh"
#include "Output.hh"
#include "ScalarFunction.hh"
#include "Sys.hh"
#include "SystemVariable.hh"
#include "UserPreferences.hh"
#include "Workspace.hh"

#include "Value.hh"

static const char * build_tag[] = { BUILDTAG, 0 };
UserPreferences UserPreferences::uprefs;

/// CYGWIN defines _B

#ifdef _B
#undef _B
#endif

//════════════════════════════════════════════════════════════════════════════
UserPreferences::UserPreferences()
   :
     append_summary(false),
     auto_OFF(false),
     backup_before_save(false),
     strict_IBM_APL2_formatting(false),
     nested_parentheses(false),
     plot_ASCII_rows(0),          //  0: preference was not provided
     plot_ASCII_columns(0),       //  0: preference was not provided
     plot_ASCII_background(-1),   // -1: preference was not provided
     control_Ds_to_exit(0),
     CPU_limit_secs(0),
     daemon(false),
     discard_indentation(false),
#define sec_def(X) X(false),
#include "Security.def"   // all start with disable_
     do_CONT(true),
     do_Color(true),
     do_not_echo(false),
     echo_CIN(false),
     emacs_arg(0),
     emacs_mode(false),
     initial_PW(DEFAULT_Quad_PW),
     initial_PW_by_user(false),
     line_history_len(500),
     no_xmodmap(false),
     line_history_path(".apl.history"),
     mem_arg(0),  // no --mem and mo MEMORY preference
     old_multi_line_strings(true),
     new_multi_line_strings(true),
     multi_line_literals(true),
     nabla_to_history(1),   // if function was modified
     output_to_cout(false),
     randomize_testfiles(false),
     raw_cin(false),
     requested_cc(CCNT_UNKNOWN),
     requested_id(0),
     requested_par(0),
     safe_mode(false),
     show_status(false),
     script_argc(0),
     silence(FULL_BANNER),
#if MINGW_SRC
     // Shared variables (⎕SVx) require the APserver auxiliary processor,
     // which exists for backward compatibility with IBM APL2 and is rarely
     // used. APserver is not supported on Windows, so default to the
     // equivalent of --noSV there to avoid a spurious "Svar_DB not
     // connected" message on every startup. Still overridable via SharedVars
     // in the preferences file or the --noSV/--SV command line options.
     //
     system_do_svars(false),
#else
     system_do_svars(true),
#endif
     tcp_port(0),
     tcp_websocket(false),
#if MINGW_SRC
     user_do_svars(false),
#else
     user_do_svars(true),
#endif
     user_profile(0),
     no_prefs(false),
     wait_ms(0),
     WINCH_sets_pw(false)
{
   gettimeofday(&session_start, 0);

#if MINGW_SRC
   feature_off("shared variables", "DEF",
               "disabled by default on Windows (no APserver)");
#endif
}
//────────────────────────────────────────────────────────────────────────────
bool
UserPreferences::collect_preferences(const std::vector<const char *> & args)
{
const bool log_startup0 = parse_args_0(args);
   if (LOG_argc_argv || log_startup0)
      {
         CERR << "argc/argv before expansion:\n";
         show_args(args);
      }

   expand_args(args);

const bool log_startup = parse_args_1() || log_startup0;
   if (LOG_argc_argv || log_startup)
      {
         CERR << "argc/argv after expansion:\n";
         show_args(expanded_args);
      }

#ifdef cfg_DYNAMIC_LOG_WANTED
   if (log_startup)   Log_control(LID_startup, true);
#endif // cfg_DYNAMIC_LOG_WANTED

   init_modules(args[0], log_startup);

   if (no_prefs)   // --noPrefs: built-in defaults only
      {
        if (log_startup)
           CERR << "--noPrefs: not reading preferences and"
                   " parallel_thresholds files" << endl;
      }
   else
      {
        // read /etc/gnu-apl.d/preferences
        read_config_file(true,  log_startup);

        // read $HOME/.config/gnu_apl/preferences
        read_config_file(false, log_startup);

        // read /etc/gnu-apl.d/parallel_thresholds
        read_threshold_file(true, log_startup);

        // read $HOME/.config/gnu_apl/parallel_thresholds
        read_threshold_file(false, log_startup);
      }

  parse_args_2(log_startup);

  return log_startup0;
}
//────────────────────────────────────────────────────────────────────────────
/// print args
void
UserPreferences::show_args(const std::vector<const char *> & args)
{
   CERR << "argc: " << args.size() << endl;
   loop(a, args.size())   CERR << "  args[" << a << "]: '"
                               << args[a] << "'" << endl;

   // tell if stdin is open or closed
   //
#if ! MINGW_SRC
   if (fcntl(STDIN_FILENO, F_GETFD))
      CERR << "stdin is: CLOSED" << endl;
   else
      CERR << "stdin is: OPEN" << endl;

   // tell if fd 3 is open or closed
   //
   if (fcntl(3, F_GETFD))
      CERR << "fd 3 is:  CLOSED" << endl;
   else
      CERR << "fd 3 is:  OPEN" << endl;
#endif // MINGW_SRC
}
//────────────────────────────────────────────────────────────────────────────
void
UserPreferences::usage(const char * prog)
{
   // skip directory components in prog
   if (const char * prog1 = strrchr(prog, '/'))   prog = prog1 + 1;

   CERR <<
"usage: " << prog << " [options]\n"
"    options: \n"
"    -h, --help           print this help\n"
"    -d                   run in the background (i.e. as daemon)\n"
"    -f file              read APL input from file\n"
"    --id proc            use processor ID proc (default: first unused > 1000)\n"
   ;

#ifdef cfg_DYNAMIC_LOG_WANTED
   CERR <<
"    -l num               turn logging facility num ON (1 ≤ num ≤ "
                             << (LID_MAX - 1) << ")\n";
#else
   CERR <<
"    -l 37                turn logging facility 37 (startup) ON\n";
#endif

#if cfg_CORE_COUNT_WANTED == -2
   CERR <<
"    --cc count           use count cores (default: all)\n";
#endif

   CERR <<
#ifndef WINDOWS
"    -C new_root          do chroot(new_root) before starting APL (root only)\n"
#endif // WINDOWS
"    --cfg                show ./configure options used and exit\n"
"    --noCIN              do not echo input (for scripting)\n"
"    --CPU_limit_secs sec set CPU time limit to 'sec' seconds\n"
"    --echoCIN            echo (final) input to COUT\n"
"    --rawCIN             do not emit escape sequences\n"
"    --to_COUT            redirect CERR to COUT (like 2>&1 in bash)\n"
"    --tcp_port port      redirect CIN/COUT/CERR to/from TCP port 'port')\n"
"    --[no]Color          start with ]XTERM ON [OFF])\n"
"    --noCONT             do not )LOAD CONTINUE or SETUP workspace on startup\n"
"    --noPrefs            do not read preferences and parallel_thresholds files\n"
"    --emacs              run in (classical) emacs mode\n"
"    --emacs_arg arg      run in emacs mode with argument 'arg'\n"
"    --eval expr          evaluate APL line expr and exit\n"
"    --gpl                show license (GPL) and exit\n"
"    --mem limit          memory limit\n"
"    -L wsname            )LOAD wsname (and not SETUP or CONTINUE) on startup\n"
"    --libroot dir        use library root dir (workspaces, wslib1...wslib9)\n"
"    --LX expr            execute APL expression expr first\n"
"    --OFF                automatically )OFF after last input file\n"
"    -p N                 use profile N in preferences files\n"
"    --par proc           use processor parent ID proc (default: no parent)\n"
"    --pack_min N         min. element count for packed ravels (sets ⎕SYL[34;2])\n"
"    --PW value           initial value of ⎕PW\n"
"    -q, --silent         do not print the welcome banner\n"
"    -s, --script         shortcut for --silent --noCIN --noCONT --noColor\n"
"    --safe               safe mode (no shared vars, no native functions)\n"
"    --show_bin_dir       show binary directory and exit\n"
"    --show_doc_dir       show documentation directory and exit\n"
"    --show_etc_dir       show system configuration directory and exit\n"
"    --show_lib_dir       show library directory and exit\n"
"    --show_src_dir       show source directory and exit\n"
"    --show_all_dirs      show all directories above and exit\n"
"    --status             show the optional features (like ]STATUS) and exit\n"
"    --strict_IBM_APL2_formatting mode\n"
"                         output format: no, yes, or parentheses (overrides\n"
"                         the preference STRICT_IBM_APL2_FORMATTING)\n"
"    --[no]SV             [do not] start APnnn (a shared variable server)\n"
"    -T testcases ...     run testcases (@file: like --TL file)\n"
"    --TM mode            test mode (for -T files):\n"
"                         0:   exit after last testcase (default)\n"
"                         1:   exit after last testcase if no error\n"
"                         2:   continue (don't exit) after last testcase\n"
"                         3:   stop testcases after first error (don't exit)\n"
"                         4:   exit after first error\n"
"                         5:   exit after first failed testcase line\n"
"                         6:   stop after first failed testcase line (don't exit)\n"
"    --TR                 randomize order of testfiles\n"
"    --TS                 append to (rather than override) summary.log\n"
"    --TL file ...        run the testcases listed in each file (one per\n"
"                         line, like -T; empty lines and lines starting with\n"
"                         # or ⍝ are ignored), or in file/zzzz_selection if\n"
"                         file is a directory (a test suite; its .tc files\n"
"                         that are not listed are reported). The files end\n"
"                         at the next option or --\n"
#ifndef WINDOWS
"    -u UID               run as user UID (root only)\n"
#endif // WINDOWS
"    -v, --version        show version information and exit\n"
"    -w milli             wait milli milliseconds at startup\n"
"    --                   end of options for the " << prog << " binary\n"
"    +APPOPT              ignored (APL application option)\n"
"    ++APPOPT ARG1        ignored (APL application option with 1 argument)\n"
"    +++APPOPT ARG1 ARG2  ignored (APL application option with 2 arguments)\n"
"       ...\n"
"\n"
"Please report problems to: bug-apl@gnu.org\n" << endl;
}
//────────────────────────────────────────────────────────────────────────────
void
UserPreferences::show_GPL(ostream & out)
{
   out <<
"\n"
"---------------------------------------------------------------------------\n"
"\n"
"    This program is GNU APL, a free implementation of the\n"
"    ISO/IEC Standard 13751, \"Programming Language APL, Extended\"\n"
"\n"
"    Copyright © 2008-2025  Dr. Jürgen Sauermann\n"
"\n"
"    This program is free software: you can redistribute it and/or modify\n"
"    it under the terms of the GNU General Public License as published by\n"
"    the Free Software Foundation, either version 3 of the License, or\n"
"    (at your option) any later version.\n"
"\n"
"    This program is distributed in the hope that it will be useful,\n"
"    but WITHOUT ANY WARRANTY; without even the implied warranty of\n"
"    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the\n"
"    GNU General Public License for more details.\n"
"\n"
"    You should have received a copy of the GNU General Public License\n"
"    along with this program.  If not, see http://www.gnu.org/licenses/.\n"
"\n"
"    ------------------------------------------------------------------------\n"
"\n"
"    The implementation of the APL matrix division functions (i.e. ⌹B, A⌹B,\n"
"    and A⌹[X]B) are based on a manual translation of some FORTRAN source\n"
"    code and comments from the LApack library (aka. liblapack, see GNU APL\n"
"    source files LApack.hh and LApack.cc for details).\n"
"\n"
"    LApack has the following copyright notices:\n"
"\n"
"    Copyright (c) 1992-2011 The University of Tennessee and The University\n"
"                           of Tennessee Research Foundation.  All rights\n"
"                           reserved.\n"
"   Copyright (c) 2000-2011 The University of California Berkeley. All\n"
"                           rights reserved.\n"
"   Copyright (c) 2006-2011 The University of Colorado Denver.  All rights\n"
"                           reserved.\n"
"\n"
"   See also: http://www.netlib.org/lapack/LICENSE\n"
"\n";
}
//────────────────────────────────────────────────────────────────────────────
bool
UserPreferences::is_APL_script(const char * filename)
{
   /* according to man execve():

       An interpreter script is a text file that has execute permission
       enabled and whose first line is of the form:

           #! interpreter [optional-arg]

    */

   if (access(filename, X_OK))   return false;
int fd = open(filename, O_RDONLY);
   if (fd == -1)   return false;

char buf[2];
   // read() returns ssize_t (-1 on error); assigning that to a size_t
   // (Blake McBride, Bugs16 minor) made a read() error become SIZE_MAX,
   // which the "!= 2" check below happened to still handle correctly,
   // but only by accident of unsigned wraparound.
   //
const ssize_t len = read(fd, buf, sizeof(buf));
   close(fd);

   if (len != 2)        return false;
   if (buf[0] != '#')   return false;
   if (buf[1] != '!')   return false;
   return true;
}
//────────────────────────────────────────────────────────────────────────────
bool
UserPreferences::parse_args_0(const std::vector<const char *> & args)
{
   for (size_t a = 1; (a + 1) < args.size(); ++a)
       {
         if (!strcmp(args[a], "-l") && strtol(args[a+1], 0, 10) == LID_startup)
            return true;
       }

   return false;
}
//────────────────────────────────────────────────────────────────────────────

#define IFOPT(x)     if (!strcmp(opt, #x))
#define IFOPT2(x, y) if ((!strcmp(opt, #x)) || (!strcmp(opt, #y)))

bool
UserPreferences::parse_args_1()
{
bool log_startup = false;
   for (size_t a = 1; a < expanded_args.size(); )
       {
         const char * opt = expanded_args[a++];
         const char * val = (a < expanded_args.size()) ? expanded_args[a] : 0;

         IFOPT( -l )
            {
              ++a;
              if (!val)
                 {
                   CERR << "-l without log level" << endl;
                   exit(a);
                 }

              log_startup = (atoi(val) == LID_startup);
              continue;
            }

         IFOPT( -p )
            {
              ++a;
              if (!val)
                 {
                   CERR << "-p without profile number" << endl;
                   exit(a);
                 }

              user_profile = atoi(val);
              continue;
            }

         IFOPT( --noPrefs )
            {
              no_prefs = true;
              continue;
            }

         IFOPT( --libroot )
            {
              ++a;
              if (!val)
                 {
                   CERR << "--libroot without directory" << endl;
                   exit(a);
                 }

              if (!LibPaths::is_lib_root(val))
                 {
                   CERR << "--libroot " << val << ": not a library root"
                           " (needs workspaces and wslib1 in it)" << endl;
                   exit(a);
                 }

              LibPaths::set_root_from_arg(val);
              continue;
            }

         IFOPT( -C )
            {
              ++a;
              if (!val)
                 {
                   CERR << "-C without directory" << endl;
                   exit(a);
                 }

#ifndef WINDOWS
#if ! MINGW_SRC
              if (chroot(val))
                 {
                   CERR << "chroot(" << val << ") failed: "
                        << strerror(errno) << endl;
                   exit(a);
                 }
#endif // ! MINGW_SRC
#endif // WINDOWS

              if (chdir("/"))
                 {
                   CERR << "chdir(\"/\") failed: "
                        << strerror(errno) << endl;
                   exit(a);
                 }

              continue;
            }

#ifndef WINDOWS
         IFOPT( -u )
            {
              ++a;
              if (!val)
                 {
                   CERR << "-u without user ID" << endl;
                   exit(a);
                 }
#if ! MINGW_SRC
              if (setuid(strtoll(val, 0, 10)))
                 {
                   CERR << "setuid(" << val << ") failed: "
                        << strerror(errno) << endl;
                   exit(a);
                 }
#endif // ! MINGW_SRC
              continue;
            }
#endif // WINDOWS
       }

   return log_startup;
}
//────────────────────────────────────────────────────────────────────────────
std::map<std::string, bool>
UserPreferences::feature_states() const
{
   // the run-time switchable features that ]STATUS reports (the features
   // that can only be switched by ./configure are reported by ]STATUS
   // directly). The names are shown by ]STATUS.
   //
std::map<std::string, bool> ret;
   ret["shared variables"]             = user_do_svars;

   // security: --safe, and the disable_xxx preferences (which are only
   // effective with SECURITY_LEVEL_WANTED=1; level 2 disables everything)
   //
#if cfg_SECURITY_LEVEL_WANTED == 0
# define SEC_OFF(x) false
#elif cfg_SECURITY_LEVEL_WANTED == 1
# define SEC_OFF(x) x
#else
# define SEC_OFF(x) true
#endif
const bool fio_off = SEC_OFF(disable_Quad_FIO);
   ret[")HOST"]                = !safe_mode;
   ret["⎕FIO processes"]       = !(safe_mode || fio_off ||
                                   SEC_OFF(disable_Quad_FIO__exec));
   ret["native functions"]     = !(safe_mode ||
                                   SEC_OFF(disable_native_functions));
   ret["⎕FIO"]                 = !fio_off;
   ret["⎕FIO open/close"]      = !(fio_off || SEC_OFF(disable_Quad_FIO__open));
   ret["⎕FIO sockets"]         = !(fio_off ||
                                   SEC_OFF(disable_Quad_FIO__socket));
   ret["⎕FIO write"]           = !(fio_off || SEC_OFF(disable_Quad_FIO__write));
   ret["⎕GTK (security)"]      = !SEC_OFF(disable_Quad_GTK);
   ret["⎕PLOT (security)"]     = !SEC_OFF(disable_Quad_PLOT);
   ret["⎕SQL (security)"]      = !SEC_OFF(disable_Quad_SQL);
   ret[")SAVE and )DUMP"]      = !SEC_OFF(disable_SAVE_command);
#undef SEC_OFF

   ret["colours"]                      = do_Color;
   ret["welcome banner"]               = silence != NO_BANNER;
   ret["CONTINUE workspace"]           = do_CONT;
   ret["echo of input lines"]          = !do_not_echo;
   ret["emacs mode"]                   = emacs_mode;
   ret["raw input"]                    = raw_cin;
   ret["automatic )OFF"]               = auto_OFF;
   ret["backup before )SAVE"]          = backup_before_save;
   ret["∇-editor lines in history"]    = nabla_to_history != 0;
   ret["xmodmap"]                      = !no_xmodmap;
   ret["IBM APL2 formatting"]          = strict_IBM_APL2_formatting;
   ret["nested items in parentheses"]  = nested_parentheses;
   ret["new multi-line strings"]       = new_multi_line_strings;
   ret["old multi-line strings"]       = old_multi_line_strings;
   ret["discard indentation"]          = discard_indentation;
   return ret;
}
//────────────────────────────────────────────────────────────────────────────
void
UserPreferences::note_feature_changes(const std::map<std::string, bool> & before,
                                      const char * source,
                                      const std::string & detail)
{
const std::map<std::string, bool> after = feature_states();
   for (const auto & fa : after)
       {
         const auto fb = before.find(fa.first);
         if (fb == before.end() || fb->second == fa.second)   continue;
         if (fa.second)   feature_on(fa.first);
         else             feature_off(fa.first, source, detail);
       }
}
//────────────────────────────────────────────────────────────────────────────
namespace
{
/// records the features that one line of a preferences file or one command
/// line option switches on or off (for ]STATUS). The destructor runs at the
/// end of the line or option, no matter how the loop iteration ends.
class Feature_watch
{
public:
   /// a line of a preferences file
   Feature_watch(UserPreferences & up, const char * src, const string & det)
   : uprefs(up),
     before(up.feature_states()),
     source(src),
     detail(det),
     args(0),
     first_arg(0),
     next_arg(0)
   {}

   /// a command line option (and its values, if any)
   Feature_watch(UserPreferences & up, const std::vector<const char *> & av,
                 size_t first, const size_t & next)
   : uprefs(up),
     before(up.feature_states()),
     source("ARGV"),
     args(&av),
     first_arg(first),
     next_arg(&next)
   {}

   ~Feature_watch()
      {
        if (args)   // a command line option: the option and its values
           {
             for (size_t a = first_arg; a < *next_arg && a < args->size(); ++a)
                 {
                   if (a != first_arg)   detail += " ";
                   detail += (*args)[a];
                 }
           }
        uprefs.note_feature_changes(before, source, detail);
      }

protected:
   UserPreferences & uprefs;
   const std::map<std::string, bool> before;
   const char * source;
   string detail;
   const std::vector<const char *> * args;
   size_t first_arg;
   const size_t * next_arg;
};
}   // namespace
//────────────────────────────────────────────────────────────────────────────
/// add the testcase files listed in a test list (one per line) like -T
/// would (for --TL list and -T @list). \b list is either the test list file
/// itself or a directory (a test suite, e.g. testsuites/main) that contains
/// it as file \b zzzz_selection. Names in the test list are relative to the
/// directory of the test list file. Empty lines and lines starting with #
/// or ⍝ are ignored, and so are leading and trailing blanks.
/// For a test suite, the .tc files in its directory that are not listed (and
/// are therefore not run) are reported, since a new testcase is easily
/// forgotten in zzzz_selection.
/// @param list_file  set to the name of the test list file that was read
/// @return false if the test list file cannot be opened
static bool
add_test_list(const char * list, UTF8_string & list_file)
{
   list_file = UTF8_string(list);
struct stat st;
const bool is_suite = stat(list, &st) == 0 && S_ISDIR(st.st_mode);
   if (is_suite)   // a test suite
      {
        if (list_file.size() && list_file.back() != '/')   list_file << "/";
        list_file << "zzzz_selection";
      }

ifstream test_list(list_file.c_str());
   if (!test_list.is_open())   return false;

   // the directory of the test list file (including the final /), to which
   // the names in it are relative
   //
UTF8_string dir;
   if (const char * slash = strrchr(list_file.c_str(), '/'))
      dir = UTF8_string(list_file.c_str(), slash + 1 - list_file.c_str());

std::vector<std::string> listed;   // the testcase files in the test list
std::string line;
bool first_line = true;
   while (std::getline(test_list, line))
      {
        // skip a UTF-8 BOM at the start of the file (Bugs39 #103)
        //
        if (first_line && !line.compare(0, 3, "\xEF\xBB\xBF"))
           line.erase(0, 3);
        first_line = false;

        // ignore leading and trailing white space (incl. \r)
        //
        const size_t from = line.find_first_not_of(" \t\r");
        if (from == std::string::npos)   continue;   // empty line
        const size_t to = line.find_last_not_of(" \t\r");
        line = line.substr(from, to + 1 - from);

        // ignore comment lines (# or ⍝)
        //
        if (line[0] == '#')                         continue;
        if (!line.compare(0, strlen("⍝"), "⍝"))   continue;

        UTF8_string filename;
        if (line[0] != '/')   filename = dir;   // relative to the test list
        filename << UTF8_string(line.c_str());
        listed.push_back(std::string(filename.c_str()));
        InputFile fam(filename, 0, true, true, false, no_LX);
        InputFile::files_todo.push_back(fam);
        InputFile::files_orig.push_back(fam);
      }

   // report the .tc files of a test suite that are not in its test list
   //
   if (is_suite)
      {
        std::vector<std::string> unlisted;
        if (DIR * d = opendir(list))
           {
             while (const dirent * entry = readdir(d))
                {
                  const std::string name(entry->d_name);
                  if (name.size() <= 3 ||
                      name.compare(name.size() - 3, 3, ".tc"))   continue;
                  const std::string filename =
                                    std::string(dir.c_str()) + name;
                  bool found = false;
                  loop(l, listed.size())
                      if (listed[l] == filename)   { found = true;   break; }
                  if (!found)   unlisted.push_back(filename);
                }
             closedir(d);
           }

        std::sort(unlisted.begin(), unlisted.end());
        loop(u, unlisted.size())
           CERR << "NOTE: " << unlisted[u] << " is not in " << list_file
                << " (inactive)" << endl;
      }

   return true;
}
//────────────────────────────────────────────────────────────────────────────
void
UserPreferences::parse_args_2(bool logit)
{
   // execve() puts the script name (and optional script arguments at the
   // end of argv.
   // For example, argv might look like this:
   //
   // /usr/bin/apl -apl-options... -- -application-options
   //
   // In general the options are the shebang of the script followed by the
   // command line options (each starting with the interpreter or script name,
   // followed by their optional arguments).

   // if GNU APL is started as aplscript, then --script is implied
   //
   {
      const char * prog = expanded_args[0];
      if (strlen(prog) >= 6 && !strcmp("script", (prog + strlen(prog) - 6)))
         {
            const Feature_watch watch(*this, "ARGV",
                                      "started as aplscript (--script)");
            do_CONT = false;               // --noCONT
            do_not_echo = true;            // --noCIN
            do_Color = false;              // --noColor
            silence = NO_BANNER;           // --silent
         }
   }

   for (size_t a = 1; a < expanded_args.size(); )
       {
         if (a == script_argc)   { ++a;   continue; }   // skip scriptname

         // ]STATUS: record the features that this option switches on or off
         //
         const Feature_watch watch(*this, expanded_args, a, a);

         const char * opt = expanded_args[a++];
         const char * val = (a < expanded_args.size()) ? expanded_args[a] : 0;

         // at this point, argv[a] is the string after opt, i.e. either the
         // next option or an argument of the current option
         //
         IFOPT( -- )   // end of options marker
            {
              break;   // for (size_t a = 1; ...
            }

         if (*opt == '+')   // APL application option
            {
              ++opt;   // skip first +
              while (*opt == '+')
                    {
                      ++opt;   // skip +
                      ++a;     // skip arg
                    }
              continue;
            }

         IFOPT( -C )
            {
              ++a;
              continue;   // -C already handled in parse_args_1()
            }

#if cfg_CORE_COUNT_WANTED == -2
         IFOPT( --cc )
            {
              ++a;
              if (!val)
                 {
                   CERR << "--cc without core count" << endl;
                   exit(a);
                 }
              requested_cc = (CoreCount)atoi(val);
              continue;
            }
#endif
         IFOPT( --cfg )
            {
              show_configure_options();
              exit(0);
            }

         IFOPT( --CPU_limit_secs )
            {
              ++a;
              if (!val)
                 {
                   CERR << "--CPU_limit_secs without seconds" << endl;
                   exit(a);
                 }
              CPU_limit_secs = atoi(val);
              continue;
            }

         IFOPT( --Color )
            {
              do_Color = true;
              continue;
            }

         IFOPT( -d )
            {
              daemon = true;
              continue;
            }

         IFOPT( --echoCIN )
            {
              echo_CIN = true;
              do_not_echo = true;
              do_Color = false;
              continue;
            }

         IFOPT( --emacs )
            {
              emacs_mode = true;
              continue;
            }

         IFOPT( --emacs_arg )
            {
              ++a;
              if (!val)
                 {
                   CERR << "--emacs_arg without argument" << endl;
                   exit(a);
                 }

              emacs_mode = true;
              emacs_arg = val;
              continue;
            }

         IFOPT( --eval )
            {
              ++a;
              if (!val)
                 {
                   CERR << "--eval without APL line" << endl;
                   exit(a);
                 }
              eval_exprs.push_back(val);
              uprefs.silence  = NO_BANNER;
              uprefs.do_Color = false;
              continue;
            }

         IFOPT( -f )
            {
              ++a;
              if (!val)
                 {
                   CERR << "-f without argument" << endl;
                   exit(a);
                 }

              const UTF8_string & filename(val);
              InputFile fam(filename, 0, false, !do_not_echo, true, no_LX);
              InputFile::files_todo.push_back(fam);
              InputFile::files_orig.push_back(fam);
              continue;
            }

         IFOPT( --gpl )
            {
              show_GPL(cout);
              exit(0);
            }

         IFOPT2( -h , --help )
            {
              usage(expanded_args[0]);
              exit(0);
            }

         IFOPT( --mem )
            {
              mem_arg = "50%";   // assume no value
              if (val)   // --huge with user-supplied value
                 {
                   ++a;   // skip val
                   mem_arg = val;
                 }

              Quad_WA::parse_mem(logit);
              continue;
            }

         IFOPT( --id )
            {
              ++a;
              if (!val)
                 {
                   CERR << "--id without processor number" << endl;
                   exit(a);
                 }

              requested_id = atoi(val);
              continue;
            }

         IFOPT( -L )
            {
              ++a;
              if (!val)
                 {
                   CERR << "-L without workspace name" << endl;
                   exit(a);
                 }

              initial_workspace = UTF8_string(val);
              continue;
            }

         IFOPT( --LX )
            {
              ++a;
              if (!val)
                 {
                   CERR << "--LX without APL expression" << endl;
                   exit(a);
                 }

              latent_expression = UTF8_string(val);
              continue;
            }

         IFOPT( -l )
            {
              ++a;
              if (val && atoi(val) == LID_startup)   logit = true;

#ifdef cfg_DYNAMIC_LOG_WANTED
              if (val)   Log_control(LogId(atoi(val)), true);
              else
                 {
                   CERR << "-l without log facility" << endl;
                   exit(a);
                 }
#else // ! cfg_DYNAMIC_LOG_WANTED
   if (val && atoi(val) == LID_startup)   ;
   else  CERR << "the -l option was ignored (requires ./configure "
                   "DYNAMIC_LOG_WANTED=yes)" << endl;
#endif // ! cfg_DYNAMIC_LOG_WANTED

              continue;
            }

         IFOPT( --noCIN )
            {
              do_not_echo = true;
              continue;
            }

         IFOPT( --to_COUT )
            {
              output_to_cout = false;
              continue;
            }

         IFOPT( --noColor )
            {
              do_Color = false;
              continue;
            }

         IFOPT( --noCONT )
            {
              do_CONT = false;
              continue;
            }

         IFOPT( --noSV )
            {
              user_do_svars = false;
              system_do_svars = false;
              continue;
            }

         IFOPT( --OFF )
            {
              auto_OFF = true;
              continue;
            }

         IFOPT( -p )
            {
              ++a;
              continue;   // -p already handled in parse_args_1()
            }

         IFOPT( --noPrefs )
            {
              continue;   // already handled in parse_args_1()
            }

         IFOPT( --libroot )
            {
              ++a;
              continue;   // already handled in parse_args_1()
            }

         IFOPT( --par )
            {
              ++a;
              if (!val)
                 {
                   CERR << "--par without processor number" << endl;
                   exit(a);
                 }
              requested_par = atoi(val);
              continue;
            }

         IFOPT( --PW )
            {
              ++a;
              if (!val)
                {
                  CERR << "--PW without screen width" << endl;
                  exit(a);
                }

              initial_PW = atoi(val);
              if (initial_PW < MIN_Quad_PW || initial_PW > MAX_Quad_PW)
                {
                  CERR << "bad --PW value (ignored)" << endl; 
                  initial_PW_by_user = false;   // since ignored
                  initial_PW = 80;
                }
              else
                {
                  Workspace::set_PW(initial_PW, LOC);
                  initial_PW_by_user = true;
                }
              continue;
            }

         IFOPT( --rawCIN )
            {
              raw_cin = true;
              continue;
            }

         IFOPT( --SV )
            {
              user_do_svars = true;
              system_do_svars = true;
              continue;
            }

         IFOPT( --safe )
            {
              safe_mode = true;
              user_do_svars = false;
              system_do_svars = false;
              continue;
            }

         IFOPT2( -s , --script )
            {
              do_CONT = false;               // --noCONT
              do_not_echo = true;            // --noCIN
              do_Color = false;              // --noColor
              silence = NO_BANNER;           // --silent
              continue;
            }

         IFOPT( --show_bin_dir )
            {
              COUT << apl_DIR__bin << endl;
              exit(0);
            }

         IFOPT( --show_doc_dir )
            {
              COUT << apl_DIR__doc << endl;
              exit(0);
            }

         IFOPT( --show_etc_dir )
            {
              COUT << apl_DIR__sysconf << endl;
              exit(0);
            }

         IFOPT( --show_lib_dir )
            {
              COUT << apl_DIR__pkglib << endl;
              exit(0);
            }

         IFOPT( --show_src_dir )
            {
              COUT << apl_DIR__src << endl;
              exit(0);
            }

         IFOPT( --show_all_dirs )
            {
              COUT << "bindir: " << apl_DIR__bin     << endl
                   << "docdir: " << apl_DIR__doc     << endl
                   << "etcdir: " << apl_DIR__sysconf << endl
                   << "libdir: " << apl_DIR__pkglib  << endl
                   << "srcdir: " << apl_DIR__src     << endl;
              exit(0);
            }

         IFOPT2( --silent , -q )
            {
              silence = NO_BANNER;
              continue;
            }

         IFOPT( -T )
            {
              do_CONT = false;

              // IO_Files::open_next_file() will exit if it sees "-"
              //
              IO_Files::need_total = true;
              for (; a < expanded_args.size(); ++a)   // inner for
                  {
                    if (!strcmp(expanded_args[a], "--"))  // end of -T args
                       {
                         ++a;   // skip --
                         break;           // inner for

                       }
                    // -T @list_file is the same as --TL list_file
                    //
                    const char * arg = expanded_args[a];

                    // like --TL: the files end at the next option (they
                    // swallowed e.g. --TS or --TL as testcases, Bugs39 #77)
                    //
                    if (arg[0] == '-' && arg[1])   break;   // next option
                    if (arg[0] == '@' && arg[1])
                       {
                         UTF8_string list_file;
                         if (!add_test_list(arg + 1, list_file))
                            {
                              CERR << "-T " << arg << ": cannot open test "
                                      "list file " << list_file << " ("
                                   << strerror(errno) << ")" << endl;
                              exit(a);
                            }
                         continue;   // inner for
                       }

                    const UTF8_string filename(arg);
                    InputFile fam(filename, 0, true, true, false, no_LX);
                    InputFile::files_todo.push_back(fam);
                    InputFile::files_orig.push_back(fam);
                  }

              continue;
            }

         IFOPT( --status )
            {
              show_status = true;
              continue;
            }

         IFOPT( --strict_IBM_APL2_formatting )
            {
              ++a;
              if (val && !strcasecmp(val, "no"))
                 {
                   strict_IBM_APL2_formatting = false;
                   nested_parentheses = false;
                 }
              else if (val && !strcasecmp(val, "yes"))
                 {
                   strict_IBM_APL2_formatting = true;
                   nested_parentheses = false;
                 }
              else if (val && !strcasecmp(val, "parentheses"))
                 {
                   strict_IBM_APL2_formatting = false;
                   nested_parentheses = true;
                 }
              else
                 {
                   CERR << "--strict_IBM_APL2_formatting needs one of no, "
                           "yes, or parentheses" << endl;
                   exit(a);
                 }
              continue;
            }

         IFOPT( --TM )
            {
              ++a;
              if (!val)
                 {
                   CERR << "--TM without test mode" << endl;
                   exit(a);
                 }
              const int shift = atoi(val);
              if (shift < 0 || shift > 6)
                 {
                   CERR << "--TM " << val << ": test mode number must be "
                           "between 0 and 6" << endl;
                   exit(a);
                 }
              const int mode = 1 << shift;
              IO_Files::test_mode = IO_Files::TestMode(mode);
              continue;
            }

         IFOPT( --TR )
            {
              randomize_testfiles = true;
              continue;
            }

         IFOPT( --TS )
            {
              append_summary = true;
              continue;
            }

         IFOPT( --TL )   // test lists: files that list testcase files
            {
              // like -T, --TL takes several arguments: all test lists up to
              // the next option or --
              //
              if (!val || val[0] == '-')
                 {
                   CERR << "--TL without test list file" << endl;
                   exit(a);
                 }

              for (; a < expanded_args.size(); ++a)   // inner for
                  {
                    const char * list = expanded_args[a];
                    if (!strcmp(list, "--"))   { ++a;   break; }   // skip --
                    if (list[0] == '-')   break;   // next option

                    UTF8_string list_file;
                    if (!add_test_list(list, list_file))
                       {
                         CERR << "--TL " << list << ": cannot open test "
                                 "list file " << list_file << " ("
                              << strerror(errno) << ")" << endl;
                         exit(a);
                       }
                  }

              do_CONT = false;
              IO_Files::need_total = true;
              continue;
            }

         IFOPT( --tcp_port )
            {
              ++a;
              if (!val)
                 {
                   CERR << "--tcp_port without port number (>0)" << endl;
                   exit(a);
                 }
              tcp_port = atoi(val);

              // Bugs28 #100(v): an out-of-range port (0, negative, or
              // > 65535) used to be accepted silently and truncated to
              // 16 bits by htons() in main.cc, so e.g. --tcp_port 99999
              // actually listened on 99999 mod 65536 = 34463 -- a
              // confusing, unannounced substitution instead of a clear
              // rejection.
              //
              if (tcp_port < 1 || tcp_port > 65535)
                 {
                   CERR << "--tcp_port: invalid port number " << tcp_port
                        << " (expecting 1-65535)" << endl;
                   exit(a);
                 }

              user_do_svars = system_do_svars = false;   // aka. --noSV
              raw_cin = true;                            // aka. --rawCIN
         //   do_not_echo = true;                        // aka. --noCIN
              continue;
            }

         IFOPT( --tcp_websocket )
            {
              tcp_websocket = true;
              continue;
            }

         IFOPT2( -v , --version )
            {
              show_version(cout);
              exit(0);
            }
         IFOPT( -u )
            {
              ++a;
              continue;   // -u already handled in parse_args_1()
            }

         IFOPT( -w )
            {
              ++a;
              if (!val)
                 {
                   CERR << "-w without milli(seconds)" << endl;
                   exit(a);
                 }
              // a negative value would become a huge usleep() (Bugs37 #64)
              char * end = 0;
              const long ms = strtol(val, &end, 10);
              if (end == val || *end || ms < 0 || ms > 1000000)
                 CERR << "bad -w value " << val
                      << " (expecting 0-1000000 milliseconds, ignored)"
                      << endl;
              else
                 wait_ms = ms;
              continue;
            }

         IFOPT( --pack_min )
            {
              ++a;
              if (!val)
                {
                  CERR << "--pack_min without element count" << endl;
                  exit(a);
                }
              const int n = atoi(val);
              if (n < 1)
                {
                  CERR << "--pack_min value must be ≥ 1 (ignored)" << endl;
                }
              else
                {
                  Quad_SYL::pack_min_length = n;
                }
              continue;
            }

         CERR << "unknown option '" << opt << "'" << endl;
         usage(expanded_args[0]);
         exit(a);
       }
#undef IFOPT
#undef IFOPT2

   if (logit)
      {
        CERR << InputFile::files_todo.size() << " input files:" << endl;
        loop(f, InputFile::files_todo.size())
            CERR << "    " << InputFile::files_todo[f].filename << endl;
      }

   if (randomize_testfiles)   InputFile::randomize_files();

   // the summary.log file of the testcases (only now, since --TS may follow
   // -T or --TL)
   //
   if (IO_Files::need_total)   IO_Files::init_summary(append_summary);

   /* Note. Let the first line of script.apl be:

      #!/home/eedjsa/apl-1.9/src/apl -l 37 --script

     apl may have been started in one off these ways:

      A.  ./apl -f script1.apl   # with script1.apl NOT executable. Then:
               expanded_args[script_argc] is:  ./apl
              InputFile::files_todo.size():    1   (from -f)
               script_argc is:                 0

      B.  ./apl -f script2.apl   # with script2.apl executable. Then:
              expanded_args[script_argc] is:   script2.apl
              InputFile::files_todo.size():    1    (from -f)
               script_argc is:                 2

      C.   ./apl
               expanded_args[script_argc] is:  ./apl
              InputFile::files_todo.size():    0    (since no -f)
               script_argc is:                 0

      D.  ./script.apl   # with script2.apl executable. Then:
              expanded_args[script_argc] is:   script2.apl
              InputFile::files_todo.size():    0    (since no -f)
              script_argc is:                  1    #!./apl
              script_argc is:                  2    #!./apl --script
              script_argc is:                  4    #!./apl -l 37 --script

      In case D. the interpreter has lost script_argc and the script file
      needs to be appended to files_todo.
    */

   if (InputFile::files_todo.size() == 0)   // no -f (cases C. and D.)
   if (script_argc > 0)                     // (case D.)
      {
        const UTF8_string & filename = expanded_args[script_argc];
        InputFile fam(filename, 0, false, !do_not_echo, true, no_LX);
        InputFile::files_todo.insert(InputFile::files_todo.begin(), fam);
      }

   // count number of testfiles
   //
   IO_Files::testcase_count = InputFile::testcase_file_count();
}
//────────────────────────────────────────────────────────────────────────────
/**
    GNU APL can be started in a number of ways:

    1. directly - argc/argv have the usual meaning. For example:
       /usr/local/bin/apl [ binargs... ]

    2. as a script without arguments on the first script line. For example:
       /usr/bin/apl SCRIPT.apl [ scriptargs... ]

    3. as a script with arguments on the first script line, e.g.
       /usr/bin/apl 'line 1 arguments' SCRIPT.apl [ scriptargs... ]

    4. On a non-GNU/linux OS; the semantics of the first script line
       is unknown.

    To make this work, 2, should be avoided and 4. should use exactly one
    argument. The following first script lines shall work (assuming GNU APL
    lives in /usr/bin:

    /usr/bin/apl --
    /usr/bin/apl -s
    /usr/bin/apl --script
    /usr/bin/apl -s --             at least on GNU/linux
    /usr/bin/apl --script --       at least on GNU/linux

    If (!) GNU APL is started from an (executable) script, then:

    A.  argv[0] is the program name (= GNU APL interpreter). I.e. the first
        item on the shebang line
            of the script, typically /usr/local/apl.
    B1. if the shebang line contains any arguments, then:
        argv[1] is the script arguments separated by blanks, and
        argv[2] is the path to the script
    B2. Otherwise (no arguments on the shebang line) then:
        argv[1] is the path to the script

    C.  the argguments from the command line (if any) follow after the path
        to the script.

    Function expand_args() does the following:

    1. expand argv[1] into multiple arguments
    2. maybe set script_argc

 **/
void
UserPreferences::expand_args(const std::vector<const char *> & args)
{
   // 1. copy the command line arguments into expanded_args.
   //
const size_t argc = args.size();
   loop(a, argc)   expanded_args.push_back(args[a]);

   if (argc <= 1)   // program name argv[0] only (no arguments to expand)
      {
        return;
      }

   // argc >= 2
   //
   if (is_APL_script(args[1]))   // case B2: script without argument
      {
        script_argc = 1;
        return;
      }

   if (argc == 2)                             return;   // not run from a script
   if (argc > 2 && !is_APL_script(args[2]))   return;   // unless B1

   /* case B1. At this point:

      args[1] is one or more argument(s) of the interpreter on the shebang
               line, separated by blanks.
      args[2] is the path to the script, and
      args[3]... are the command line arguments given by the user
                  when starting the script.
      expand argv[1], possibly stopping at --
    */
const char * apl_args = args[1];   // the args after e.g. /usr/bin/apl
   if (!strchr(apl_args, ' '))   // single option
      {
        script_argc = 2;   // script name and one script argument
        return;
      }

   // remove expanded_args[1] and insert the expanded expanded_args[1] instead
   // 
   expanded_args.erase(expanded_args.begin() + 1);
   script_argc = 1;   // script name
   for (int index = 1;;)
       {
         // skip leading whitespace
         //
         while (*apl_args && UTF8(*apl_args) <= ' ')   ++apl_args;

         if (*apl_args == 0)   break;

         if (!strcmp(apl_args, "--"))        // "--" at end of apl_args
            {
              expanded_args.insert(expanded_args.begin() + index++, "--");
              ++script_argc;
              break;   // done
            }

         if (!strncmp(apl_args, "--", 2) &&
               UTF8(apl_args[2]) <= ' ')   // "--" somewhere in apl_args
                                              // (UTF8: --ü is not "--",
                                              // Bugs43 #47)
            {
              expanded_args.insert(expanded_args.begin() + index++, "--");
              ++script_argc;
              apl_args += 2;   // skip "--"
              continue;
            }

         const char * arg_end = strchr(apl_args, ' ');
         if (arg_end)   // more arguments
            {
              const int arg_len = arg_end - apl_args;
              char * arg = new char[arg_len + 1];
              memcpy(arg, apl_args, arg_len);
              arg[arg_len] = 0;
              expanded_args.insert(expanded_args.begin() + index++, arg);
              ++script_argc;
              apl_args += arg_len;
            }
         else           // last argument
            {
              const char * arg = strdup(apl_args);
              if (!arg)   break;
              expanded_args.insert(expanded_args.begin() + index++, arg);
              ++script_argc;
              break;
            }
       }
}
//────────────────────────────────────────────────────────────────────────────
void
UserPreferences::show_version(ostream & out)
{
   out << "BUILDTAG:" << endl
       << "---------" << endl;
   for (const char ** bt = build_tag; *bt; ++bt)
       {
         switch(bt - build_tag)
            {
              case 0:  out << "    Project:        ";   break;
              case 1:  out << "    Version / SVN:  ";   break;
              case 2:  out << "    Build Date:     ";   break;
              case 3:  out << "    Build OS:       ";   break;
              case 4:  out << "    config.status:  ";   break;
              default: out << "    [" << bt - build_tag << "] ";
            }
         out << *bt << endl;
       }

   out << "    Archive SVN:   " << ARCHIVE_SVN << endl;

   Output::set_color_mode(Output::COLM_OUTPUT);
}
//────────────────────────────────────────────────────────────────────────────
void
UserPreferences::show_configure_options()
{
   enum { value_size = sizeof(Value),
          cell_size  = sizeof(Cell),
          header_size = value_size - cell_size * cfg_SHORT_VALUE_LENGTH_WANTED,
        };

   CERR << endl << "configurable options:" << endl <<
                   "---------------------" << endl <<

   "    ASSERT_LEVEL_WANTED=" << cfg_ASSERT_LEVEL_WANTED
        << is_default(cfg_ASSERT_LEVEL_WANTED == 1)
   << endl <<

   "    SECURITY_LEVEL_WANTED=" << cfg_SECURITY_LEVEL_WANTED
        << is_default(cfg_SECURITY_LEVEL_WANTED == 0)
   << endl <<

   "    APSERVER_PATH=" << cfg_APSERVER_PATH
        << is_default(!strcmp(cfg_APSERVER_PATH, "/tmp/GNU-APL/APserver"))
   << endl <<

   "    APSERVER_PORT=" << cfg_APSERVER_PORT
        << is_default(cfg_APSERVER_PORT == 16366)
   << endl <<

   "    APSERVER_TRANSPORT=" << cfg_APSERVER_TRANSPORT
        << is_default(cfg_APSERVER_TRANSPORT == 0)
   << endl <<

   "    CORE_COUNT_WANTED=" << cfg_CORE_COUNT_WANTED <<
#if   cfg_CORE_COUNT_WANTED == -3
   "  (= ⎕SYL)"
#elif cfg_CORE_COUNT_WANTED == -2
   "  (= argv (--cc))"
#elif cfg_CORE_COUNT_WANTED == -1
   "  (= all)"
#elif cfg_CORE_COUNT_WANTED == 0
   "  (= sequential) (default)"
#else
   ""
#endif
   << endl <<

#ifdef cfg_DYNAMIC_LOG_WANTED
   "    DYNAMIC_LOG_WANTED=yes"
#else
   "    DYNAMIC_LOG_WANTED=no (default)"
#endif
   << endl <<

   "    MAX_RANK_WANTED="     << cfg_MAX_RANK_WANTED
        << is_default(cfg_MAX_RANK_WANTED == 8)
   << endl <<
   "    MAX_DEPTH_WANTED="    << cfg_MAX_DEPTH_WANTED
        << is_default(cfg_MAX_DEPTH_WANTED == 254)
   << endl <<

#ifdef cfg_RATIONAL_NUMBERS_WANTED
   "    RATIONAL_NUMBERS_WANTED=yes"
#else
   "    RATIONAL_NUMBERS_WANTED=no (default)"
#endif
   << endl <<

   "    SHORT_VALUE_LENGTH_WANTED=" << cfg_SHORT_VALUE_LENGTH_WANTED
        << is_default(cfg_SHORT_VALUE_LENGTH_WANTED == 1)
        << ", therefore:" << endl <<
   "        sizeof(Value)       : "  << value_size  << " bytes" << endl <<
   "        sizeof(Cell)        :  " << cell_size   << " bytes" << endl <<
   "        sizeof(Value header): "  << header_size << " bytes" << endl
   << endl <<

#ifdef cfg_VALUE_CHECK_WANTED
   "    VALUE_CHECK_WANTED=yes"
#else
   "    VALUE_CHECK_WANTED=no (default)"
#endif
   << endl <<

#ifdef cfg_VALUE_HISTORY_WANTED
   "    VALUE_HISTORY_WANTED=yes"
#else
   "    VALUE_HISTORY_WANTED=no (default)"
#endif
   << endl <<

#ifdef cfg_VF_TRACING_WANTED
   "    VF_TRACING_WANTED=yes"
#else
   "    VF_TRACING_WANTED=no (default)"
#endif
   << endl <<

#ifdef cfg_VISIBLE_MARKERS_WANTED
   "    VISIBLE_MARKERS_WANTED=yes"
#else
   "    VISIBLE_MARKERS_WANTED=no (default)"
#endif
   << endl
   << endl

   // optional-library capabilities: whether this exact binary was built
   // with each optional feature or not (compile-time, from config.h) --
   // NOT whether the feature is usable/reachable at runtime (e.g.
   // apl_POSTGRES=1 only means the PostgreSQL client library was found and
   // linked at build time; it says nothing about whether a PostgreSQL
   // server is actually running or reachable). Printed here (and so
   // captured for free by anything that already runs 'apl --cfg', such as
   // Automated_Test_Report.sh's culprits_env.txt) so a bug report never
   // has to leave this as a guess -- matches Cmd_HOST::have_capability()'s
   // ]NEXTFILE HAVE-/NO- capability names one-for-one where one exists.
   << "optional-library capabilities (this binary):" << endl
   << "---------------------------------------------" << endl
   << "    ⎕FFT (FFT)        =" << apl_FFT      << endl
   << "    GSL                =" << apl_GSL      << endl
   << "    GTK (GTK3)         =" << apl_GTK3     << endl
   << "    GUI                =" << apl_GUI      << endl
   << "    ⎕RE (PCRE)         =" << apl_PCRE     << endl
   << "    ⎕PNG (PNG)         =" << apl_PNG      << endl
   << "    POSTGRES           =" << apl_POSTGRES << endl
   << "    SQLITE3            =" << apl_SQLITE3  << endl
   << "    X11                =" << apl_X11      << endl
   << "    XCB                =" << apl_XCB      << endl
   << endl

   << "how ./configure was (probably) called:" << endl
   << "--------------------------------------" << endl
   << "    " cfg_CONFIGURE_ARGS << endl
   << endl;

   show_version(CERR);
}
//────────────────────────────────────────────────────────────────────────────
FILE *
UserPreferences::open_user_file(const char * fname, char * filename,
                                bool sys, bool log_startup)
{
   if (sys)   // filename in /etc/gnu-apl.d/preferences
      {
#if MINGW_SRC
        // On Windows the install directory ($PROFILE\apl) serves the same
        // role as /etc/gnu-apl.d: preferences lives directly inside it.
        snprintf(filename, APL_PATH_MAX,
                 "%s\\%s", LibPaths::get_APL_lib_root(), fname);
#else // ! MINGW_SRC
        snprintf(filename, APL_PATH_MAX,
                 "%s/gnu-apl.d/%s", apl_DIR__sysconf, fname);
#endif // MINGW_SRC
      }
   else       // try $HOME/.gnu_apl
      {
        const char * HOME = getenv("HOME");
        if (HOME == 0)
           {
             if (log_startup)
                CERR << "environment variable 'HOME' is not defined!" << endl;
             return 0;
           }

        snprintf(filename, APL_PATH_MAX, "%s/.gnu-apl/%s", HOME, fname);
        filename[APL_PATH_MAX] = 0;

        // check that $HOME/.gnu-apl/preferences exist and fall back to
        // $HOME/.config gnu-apl/preferences if not
        //
        if (access(filename, F_OK) != 0)   // file does not exist
           {
             snprintf(filename, APL_PATH_MAX,
                      "%s/.config/gnu-apl/%s", HOME, fname);
           }
      }

   filename[APL_PATH_MAX] = 0;

FILE * f = fopen(filename, "r");
   if (f == 0)
      {
         if (log_startup)
            CERR << "Not reading config file " << filename
                 << " (" << strerror(errno) << ")" << endl;
         return 0;
      }

   if (log_startup)
      CERR << "Reading config file " << filename << " ..." << endl;

   return f;
}
//────────────────────────────────────────────────────────────────────────────
void
UserPreferences::read_config_file(bool sys, bool log_startup)
{
char filename[APL_PATH_MAX + 1];

FILE * fp = open_user_file("preferences", filename, sys, log_startup);
FileReader reader(fp);
   if (!reader)   return;

int line = 0;
int file_profile = 0;   // the current profile in the preferences file
   for (;;)
       {
         enum { BUFSIZE = 4000 };   // was 200 (Bugs39 #80)
         char buffer[BUFSIZE + 1];
         const char * s = reader.fgets(buffer, BUFSIZE);
         if (s == 0)   break;   // end of file

         buffer[BUFSIZE] = 0;
         ++line;

         // a line that is too long: report it and skip its rest (which was
         // read as the next line before, Bugs39 #80)
         //
         if (strlen(buffer) == BUFSIZE - 1 && buffer[BUFSIZE - 2] != '\n')
            {
              CERR << "line " << line << " of config file " << filename
                   << " is too long (ignored)" << endl;
              char rest[BUFSIZE + 1];
              while (const char * r = reader.fgets(rest, BUFSIZE))
                  if (strchr(r, '\n'))   break;
              continue;
            }

         // skip leading spaces
         //
         while (*s && UTF8(*s) <= ' ')   ++s;

         if (*s == 0)     continue;   // empty line
         if (*s == '#')   continue;   // comment line

         // the entire line (s may be modified below)
         const std::string full_line(s);

         char opt[BUFSIZE] = { 0 };
         char arg[BUFSIZE] = { 0 };
         int d[100];
         const int count = sscanf(s, "%s"
                   " %s %X %X %X %X %X %X %X %X %X"
                   " %X %X %X %X %X %X %X %X %X %X"
                   " %X %X %X %X %X %X %X %X %X %X"
                   " %X %X %X %X %X %X %X %X %X %X"
                   " %X %X %X %X %X %X %X %X %X %X"
                   " %X %X %X %X %X %X %X %X %X %X"
                   " %X %X %X %X %X %X %X %X %X %X"
                   " %X %X %X %X %X %X %X %X %X %X"
                   " %X %X %X %X %X %X %X %X %X %X"
                   " %X %X %X %X %X %X %X %X %X %X",
              opt, arg,  d+ 1, d+ 2, d+ 3, d+ 4, d+ 5, d+ 6, d+ 7, d+ 8, d+ 9,
                   d+10, d+11, d+12, d+13, d+14, d+15, d+16, d+17, d+18, d+19,
                   d+20, d+21, d+22, d+23, d+24, d+25, d+26, d+27, d+28, d+29,
                   d+30, d+31, d+32, d+33, d+34, d+35, d+36, d+37, d+38, d+39,
                   d+40, d+41, d+42, d+43, d+44, d+45, d+46, d+47, d+48, d+49,
                   d+50, d+51, d+52, d+53, d+54, d+55, d+56, d+57, d+58, d+59,
                   d+60, d+61, d+62, d+63, d+64, d+65, d+66, d+67, d+68, d+69,
                   d+70, d+71, d+72, d+73, d+74, d+75, d+76, d+77, d+78, d+79,
                   d+80, d+81, d+82, d+83, d+84, d+85, d+86, d+87, d+88, d+89,
                   d+90, d+91, d+92, d+93, d+94, d+95, d+96, d+97, d+98, d+99);

         // NO-XMODMAP is the only option that can be given without a value
         //
         if (count < 2 && !(count == 1 && !strcasecmp(opt, "NO-XMODMAP")))
            {
              CERR << "bad tag or value at line " << line
                   << " of config file " << filename << " (ignored)" << endl;
              continue;
            }
         d[0] = strtoll(arg, 0, 16);

         // ]STATUS: record the features that this line switches on or off
         //
         char where[BUFSIZE + 40];
         SPRINTF(where, "line %d: %s %s", line, opt, arg)
         const Feature_watch watch(*this, sys ? "PSYS" : "PUSER", where);

         const bool yes = !strcasecmp(arg, "YES"     )
                       || !strcasecmp(arg, "ENABLED" )
                       || !strcasecmp(arg, "ON"      );

         const bool no  = !strcasecmp(arg, "NO"      )
                       || !strcasecmp(arg, "DISABLED")
                       || !strcasecmp(arg, "OFF"     ) ;

         const bool yes_no  = yes || no;

         // first check for profile commands and continue if we are in the
         // wrong profile. Profile 0 in the file matches all profiles of
         // the user while Profile N > 0 in the file requires the same
         // profile requested by the user.
         //
         if (!strcasecmp(opt, "PROFILE"))   // Never ignore Profile entries
            {
              file_profile = atoi(arg);
              continue;
            }

         if (file_profile && (file_profile != user_profile))   continue;

         // set up pointers to arguments...
         //
         const char * sargs[100];
         char * p = buffer;
         int sargs_idx = 0;
         for (;;)
            {
              while (*p && UTF8(*p) <= ' ')   ++p;    // discard leading whitespace
              if (*p == 0)   break;

              if (p[0] == '/' && p[1] == '/')   break;   // comment

              // leave room for the "NUL" terminator stored below
              if (sargs_idx >= int(sizeof(sargs)/sizeof(*sargs)) - 1)   break;

              const char * arg = p;
              sargs[sargs_idx++] = arg;         // store start of argument
              while (*p > ' ')   ++p;           // skip non-whitespaces
              if (*p)   *p++ = 0;
              else      break;
            }

         // some args could be non-numeric
         //
         if (0 && sargs_idx < count)   // bogus assertion (disable it)
            {
               CERR << "sargs_idx: "          << sargs_idx << endl
                    << "count: "              << count << endl
                    << "file_profile: "       << file_profile << endl
                    << "sargs[" << (sargs_idx-1)
                                << "]: " << sargs[sargs_idx-1] << endl
                    ;

               Assert(0);
            }
         sargs[sargs_idx] = "NUL";              // terminating 0

         if (!strcasecmp(opt, "COLOR"))
            {
              if (yes_no)   // user said "YES" or "NO"
                 {
                   // if the user said "Yes" (which is an obsolete setting)
                   // then use_curses is cleared because at the time when
                   // "Yes" was valid, curses was not yet implemented.
                   //
                   do_Color = yes;
                 }

              if (!strcasecmp(arg, "ANSI"))
                 {
                   do_Color = true;
                 }
              else if (!strcasecmp(arg, "CURSES"))
                 {
                   do_Color = true;
                 }
            }
         else if (!strcasecmp(opt, "KEYBOARD"))
            {
              // obsolete
            }
         else if (!strcasecmp(opt, "WELCOME"))
            {
              if (yes)                              silence = FULL_BANNER;
              else if (no)                          silence = NO_BANNER;
              else if (!strcasecmp(arg, "BRIEF"))   silence = BRIEF_BANNER;
            }
         else if (yes_no && !strcasecmp(opt, "SHAREDVARS"))
            {
              user_do_svars = yes;
              system_do_svars = yes;
            }
         else if (!strcasecmp(opt, "LOGGING"))
            {
              d[0] = strtoll(arg, 0, 10);   // decimal!
              Log_control(LogId(d[0]), true);
              log_startup && CERR << "    logging facility " << d[0]
                                  << " enabled in " << filename << endl;
            }
         else if (!strcasecmp(opt, "CIN-SEQUENCE"))
            {
              loop(sa, sargs_idx)
                  Output::color_CIN[sa] = decode_ASCII(sargs[sa + 1], filename, line);
            }
         else if (!strcasecmp(opt, "COUT-SEQUENCE"))
            {
              loop(sa, sargs_idx)
                  Output::color_COUT[sa] = decode_ASCII(sargs[sa + 1], filename, line);
            }
         else if (!strcasecmp(opt, "CERR-SEQUENCE"))
            {
              loop(sa, sargs_idx)
                  Output::color_CERR[sa] = decode_ASCII(sargs[sa + 1], filename, line);
            }
         else if (!strcasecmp(opt, "UERR-SEQUENCE"))
            {
              loop(sa, sargs_idx)
                  Output::color_UERR[sa] = decode_ASCII(sargs[sa + 1], filename, line);
            }
         else if (!strcasecmp(opt, "RESET-SEQUENCE"))
            {
              loop(sa, sargs_idx)
                 Output::color_RESET[sa] = decode_ASCII(sargs[sa + 1], filename, line);
            }
         else if (!strcasecmp(opt, "CLEAR-EOL-SEQUENCE"))
            {
              loop(sa, sargs_idx)
                 Output::clear_EOL[sa] = decode_ASCII(sargs[sa + 1], filename, line);
            }
         else if (!strcasecmp(opt, "CLEAR-EOS-SEQUENCE"))
            {
              loop(sa, sargs_idx)
                 Output::clear_EOS[sa] = decode_ASCII(sargs[sa + 1], filename, line);
            }
         else if (!strcasecmp(opt, "KEY-CURSOR-UP"))
            {
              loop(sa, sargs_idx)
                 Output::ESC_CursorUp[sa] = decode_ASCII(sargs[sa + 1], filename, line);
            }
         else if (!strcasecmp(opt, "KEY-CURSOR-DOWN"))
            {
              loop(sa, sargs_idx)
                 Output::ESC_CursorDown[sa] = decode_ASCII(sargs[sa + 1], filename, line);
            }
         else if (!strcasecmp(opt, "KEY-CURSOR-RIGHT"))
            {
              loop(sa, sargs_idx)
                 Output::ESC_CursorRight[sa] = decode_ASCII(sargs[sa + 1], filename, line);
            }
         else if (!strcasecmp(opt, "KEY-CURSOR-LEFT"))
            {
              loop(sa, sargs_idx)
                 Output::ESC_CursorLeft[sa] = decode_ASCII(sargs[sa + 1], filename, line);
            }
         else if (!strcasecmp(opt, "KEY-CURSOR-END"))
            {
              loop(sa, sargs_idx)
                 Output::ESC_CursorEnd[sa] = decode_ASCII(sargs[sa + 1], filename, line);
            }
         else if (!strcasecmp(opt, "KEY-CURSOR-HOME"))
            {
              loop(sa, sargs_idx)
                 Output::ESC_CursorHome[sa] = decode_ASCII(sargs[sa + 1], filename, line);
            }
         else if (!strcasecmp(opt, "KEY-INSMODE"))
            {
              loop(sa, sargs_idx)
                 Output::ESC_InsertMode[sa] = decode_ASCII(sargs[sa + 1], filename, line);
            }
         else if (!strcasecmp(opt, "KEY-DELETE"))
            {
              loop(sa, sargs_idx)
                 Output::ESC_Delete[sa] = decode_ASCII(sargs[sa + 1], filename, line);
            }
         else if (!strcasecmp(opt, "CIN-FOREGROUND"))
            {
              Output::color_CIN_foreground = atoi(arg);
            }
         else if (!strcasecmp(opt, "CIN-BACKGROUND"))
            {
              Output::color_CIN_background = atoi(arg);
            }
         else if (!strcasecmp(opt, "COUT-FOREGROUND"))
            {
              Output::color_COUT_foreground = atoi(arg);
            }
         else if (!strcasecmp(opt, "COUT-BACKGROUND"))
            {
              Output::color_COUT_background = atoi(arg);
            }
         else if (!strcasecmp(opt, "CERR-FOREGROUND"))
            {
              Output::color_CERR_foreground = atoi(arg);
            }
         else if (!strcasecmp(opt, "CERR-BACKGROUND"))
            {
              Output::color_CERR_background = atoi(arg);
            }
         else if (!strcasecmp(opt, "UERR-FOREGROUND"))
            {
              Output::color_UERR_foreground = atoi(arg);
            }
         else if (!strcasecmp(opt, "UERR-BACKGROUND"))
            {
              Output::color_UERR_background = atoi(arg);
            }
         else if (!strncasecmp(opt, "LIBREF-", 7))
            {
              // exactly one digit N (atoi() made e.g. LIBREF-abc library 0,
              // Bugs39 #80)
              const bool one_digit = opt[7] >= '0' && opt[7] <= '9' &&
                                     opt[8] == 0;
              const int lib_ref = one_digit ? opt[7] - '0' : -1;
              if (lib_ref < 0 || lib_ref > 9)
                 {
                   CERR << "bad library reference number in " << opt
                        << " at line " << line << " of config file "
                        << filename << " (ignored)" << endl;
                   continue;
                 }

              // option --libroot overrides the LIBREF-N settings
              if (LibPaths::is_root_from_arg())   continue;

              // the rest of the line (a path may contain blanks; only its
              // first word was used, Bugs39 #80)
              //
              // UTF8: a byte ≥ 0x80 is no white space (Bugs42 #36)
              //
              const char * path = full_line.c_str() + strlen(opt);
              while (*path && UTF8(*path) <= ' ')   ++path;
              UTF8_string arg_utf(path);

              // but a # or // after white space starts a comment, like for
              // the other options (Bugs40 #53)
              //
              for (size_t a = 1; a < arg_utf.size(); ++a)
                  {
                    // unsigned: a byte of a UTF-8 character (≥ 0x80) is
                    // no white space (Bugs41 #69)
                    if (UTF8(arg_utf[a - 1]) > ' ')   continue;
                    if (arg_utf[a] == '#' ||
                        (arg_utf[a] == '/' && a + 1 < arg_utf.size() &&
                         arg_utf[a + 1] == '/'))
                       {
                         arg_utf.resize(a);
                         break;
                       }
                  }

              while (arg_utf.size() && arg_utf.back() <= ' ')
                    arg_utf.pop_back();
              LibPaths::set_lib_dir(LibRef(lib_ref), arg_utf,
                                    sys ? LibPaths::LibDir::CSRC_PREF_SYS
                                        : LibPaths::LibDir::CSRC_PREF_HOME);
            }
         else if (!strcasecmp(opt, "READLINE_HISTORY_LEN"))
            {
              const int n = atoi(arg);
              if (n < 0)
                 {
                   CERR << "READLINE_HISTORY_LEN value must be >= 0 "
                           "(ignored) at line " << line << " of config "
                           "file " << filename << endl;
                 }
              else
                 {
                   line_history_len = n;
                 }
            }
         else if (!strcasecmp(opt, "READLINE_HISTORY_PATH"))
            {
              // If 'arg' starts with "~/", expand ~ -> $HOME
              if (arg[0] == '~' && arg[1] == '/') 
                 {
                   const char * HOME = getenv("HOME");
                   if (HOME == 0)
                      {
                        if (log_startup)
                           CERR << "environment variable 'HOME' is not "
                                   "defined for '~' expansion, will use "
                                << (arg + 2) << endl;
                        line_history_path = UTF8_string(arg + 2);
                      }
                   else
                      {
                        line_history_path = UTF8_string(HOME);
                        line_history_path << (arg + 1);
                      }
                 }
              else line_history_path = UTF8_string(arg);
            }
         else if (!strcasecmp(opt, "MEMORY"))
            {
              // a bad MEMORY line here used to be misreported as a
              // --mem command-line problem (parse_mem()'s messages
              // hardcoded that name regardless of caller). See
              // Bugs27 #59(f).
              //
              mem_arg = strdup(arg);
              Quad_WA::parse_mem(false, "MEMORY (preferences file)");
            }
         else if (!strcasecmp(opt, "NABLA-TO-HISTORY"))
            {
              if      (!strcasecmp(arg, "NEVER"))      nabla_to_history = 0;
              else if (!strcasecmp(arg, "MODIFIED"))   nabla_to_history = 1;
              else if (!strcasecmp(arg, "ALWAYS"))     nabla_to_history = 2;
              else   CERR << "bad value " << arg << " for NABLA-TO-HISTORY"
                        << " at line " << line << " of config file "
                        << filename << " (ignored)" << endl;
            }
         else if (yes_no && !strcasecmp(opt, "BACKUP_BEFORE_SAVE"))
            {
              backup_before_save = yes;
            }
         else if (!strcasecmp(opt, "STRICT_IBM_APL2_FORMATTING"))
            {
              if (yes_no)
                 {
                   strict_IBM_APL2_formatting = yes;
                   nested_parentheses = false;
                 }
              else if (!strcasecmp(arg, "PARENTHESES"))
                 {
                   strict_IBM_APL2_formatting = false;
                   nested_parentheses = true;
                 }
              else   CERR << "bad value " << arg
                          << " for STRICT_IBM_APL2_FORMATTING"
                          << " at line " << line << " of config file "
                          << filename << " (ignored)" << endl;
            }
         else if (!strcasecmp(opt, "plot-ASCII-rows"))
            {
              const int n = atoi(arg);
              if (n < 0)
                 CERR << "plot-ASCII-rows value must be >= 0 (ignored) "
                         "at line " << line << " of config file "
                      << filename << endl;
              else
                 plot_ASCII_rows = n;
            }
         else if (!strcasecmp(opt, "plot-ASCII-columns"))
            {
              const int n = atoi(arg);
              if (n < 0)
                 CERR << "plot-ASCII-columns value must be >= 0 (ignored) "
                         "at line " << line << " of config file "
                      << filename << endl;
              else
                 plot_ASCII_columns = n;
            }
         else if (!strcasecmp(opt, "plot-ASCII-background"))
            {
              plot_ASCII_background = strtol(arg, 0, 0);
            }
         else if (!strcasecmp(opt, "KEYBOARD_LAYOUT_FILE"))
            {
              keyboard_layout_file = UTF8_string(arg);
            }
         else if (!strcasecmp(opt, "NO-XMODMAP"))
            {
              no_xmodmap = !no;   // NO-XMODMAP [ YES | NO ], default YES
            }
         else if (!strcasecmp(opt, "CONTROL-Ds-TO-EXIT"))
            {
              control_Ds_to_exit = atoi(arg);
            }
         else if (!strcasecmp(opt, "INITIAL-⎕PW"))
            {
              initial_PW = atoi(arg);
              if (initial_PW < MIN_Quad_PW || initial_PW > MAX_Quad_PW)
                 {
                   CERR << "bad value " << arg << " for INITIAL-⎕PW (ignored)"
                        << endl;
                   initial_PW_by_user = false;
                   initial_PW = 80;
                 }
              else
                 {
                   Workspace::set_PW(initial_PW, LOC);
                   initial_PW_by_user = true;
                 }
            }
         else if (!strcasecmp(opt, "Multi-Line-Strings"))
            {
              old_multi_line_strings = yes;
              new_multi_line_strings = yes;
            }
         else if (!strcasecmp(opt, "New-Multi-Line-Strings"))
            {
              new_multi_line_strings = yes;
            }
         else if (!strcasecmp(opt, "Old-Multi-Line-Strings"))
            {
              old_multi_line_strings = yes;
            }
         else if (!strcasecmp(opt, "Multi-Line-Literals"))
            {
              multi_line_literals = yes;
            }
         else if (!strcasecmp(opt, "WINCH-SETS-⎕PW"))
            {
              WINCH_sets_pw = yes;
            }
         else if (!strcasecmp(opt, "AUTO-OFF"))
            {
              auto_OFF = yes;
            }
         else if (!strcasecmp(opt, "DISCARD-INDENTATION"))
            {
              discard_indentation = yes;
            }

         else if (!strcasecmp(opt, "OUTPUT-TO-COUT"))
            {
              output_to_cout = yes;
            }

         // security facilities...
         //
#define sec_def(X) else if (!strcasecmp(opt, #X)) X = yes;
#include "Security.def"

         else
            {
              CERR << "Invalid option '" << opt << "' in preferences file "
                   << filename << " (ignored)" << endl;
            }
       }
}
//────────────────────────────────────────────────────────────────────────────
int
UserPreferences::decode_ASCII(const char * strg, const char * filename,
                               int line)
{
   if (!strcmp(strg, "NUL"))   return 0x00;
   if (!strcmp(strg, "SOH"))   return 0x01;
   if (!strcmp(strg, "STX"))   return 0x02;
   if (!strcmp(strg, "ETX"))   return 0x03;
   if (!strcmp(strg, "EOT"))   return 0x04;
   if (!strcmp(strg, "ENQ"))   return 0x05;
   if (!strcmp(strg, "ACK"))   return 0x06;
   if (!strcmp(strg, "BEL"))   return 0x07;
   if (!strcmp(strg, "BS"))   return 0x08;
   if (!strcmp(strg, "HT"))    return 0x09;
   if (!strcmp(strg, "LF"))    return 0x0A;
   if (!strcmp(strg, "VT"))    return 0x0B;
   if (!strcmp(strg, "FF"))    return 0x0C;
   if (!strcmp(strg, "CR"))    return 0x0D;
   if (!strcmp(strg, "SO"))    return 0x0E;
   if (!strcmp(strg, "SI"))    return 0x0F;
   if (!strcmp(strg, "DLE"))   return 0x10;
   if (!strcmp(strg, "DC1"))   return 0x11;
   if (!strcmp(strg, "DC2"))   return 0x12;
   if (!strcmp(strg, "DC3"))   return 0x13;
   if (!strcmp(strg, "DC4"))   return 0x14;
   if (!strcmp(strg, "NAK"))   return 0x15;
   if (!strcmp(strg, "SYN"))   return 0x16;
   if (!strcmp(strg, "ETB"))   return 0x17;
   if (!strcmp(strg, "CAN"))   return 0x18;
   if (!strcmp(strg, "EM"))    return 0x19;
   if (!strcmp(strg, "SUB"))   return 0x1A;
   if (!strcmp(strg, "ESC"))   return 0x1B;
   if (!strcmp(strg, "FS"))    return 0x1C;
   if (!strcmp(strg, "GS"))    return 0x1D;
   if (!strcmp(strg, "RS"))    return 0x1E;
   if (!strcmp(strg, "US"))    return 0x1F;

   if (strlen(strg) == 1)   return *strg;                  // single char
   if (strlen(strg) == 2)   return strtoll(strg, 0, 16);   // hex value, e.g. 4C
   CERR << "invalid parameter " << strg;
   if (filename)   CERR << " at line " << line << " of config file "
                         << filename;
   else            CERR << " in preferences file";
   CERR << " (ignored)" << endl;
   return -1;
}
//────────────────────────────────────────────────────────────────────────────
void
UserPreferences::read_threshold_file(bool sys, bool log_startup)
{
char filename[APL_PATH_MAX + 1];

FileReader reader(open_user_file("parallel_thresholds",
                  filename, sys, log_startup));
   if (!reader)   return;

int line = 0;
   for (;;)
       {
         enum { BUFSIZE = 4000 };   // was 200 (Bugs39 #80)
         char buffer[BUFSIZE + 1];
         const char * s = reader.fgets(buffer, BUFSIZE);
         if (s == 0)   break;   // end of file

         buffer[BUFSIZE] = 0;
         ++line;

         // a line that is too long: report it and skip its rest (which was
         // read as the next line before, Bugs39 #80)
         //
         if (strlen(buffer) == BUFSIZE - 1 && buffer[BUFSIZE - 2] != '\n')
            {
              CERR << "line " << line << " of config file " << filename
                   << " is too long (ignored)" << endl;
              char rest[BUFSIZE + 1];
              while (const char * r = reader.fgets(rest, BUFSIZE))
                  if (strchr(r, '\n'))   break;
              continue;
            }

         // skip leading spaces
         //
         while (*s && UTF8(*s) <= ' ')   ++s;

         if (*s == 0)     continue;   // empty line
         if (*s == '#')   continue;   // comment line or #undef

         // eg. perfo_2(F12_MINUS, _AB, "A - B",  25 )
         //
         const char * p = strstr(s, "perfo_");
         if (p == 0)   continue;

         p += 6;   // skip "perfo_"
         const int macro_type = *p++ - '0';
         if (macro_type < 1 || macro_type > 3)
            {
               CERR << "Bad macro in file " << filename
                    << " line " << line << endl;
               continue;
            }

         // macro arguments: (param, p_ab, p_txt, p_be)
         //
         {
           const char * param = strchr(p, '(');
           if (param == 0)   goto param_error;
           skip_spaces(++param);

           const char * p_ab = strchr(param, ',');
           if (p_ab == 0)   goto param_error;
           skip_spaces(++p_ab);
           const int i_ab = p_ab[1] == 'A' ? 2 : 1;

           const char * p_txt = strchr(p_ab, ',');
           if (p_txt == 0)   goto param_error;
           skip_spaces(++p_txt);

           const char * p_be = strchr(p_txt, ',');
           if (p_be == 0)   goto param_error;
           skip_spaces(++p_be);

           const ShapeItem value = strtoll(p_be, 0, 0);

         enum { _B = 1, _AB = 2 };
#define perfo_1(bif, ab, _name, th)   if (!strncmp(param, #bif, strlen(#bif))) \
   set_threshold(&Bif_ ## bif::fun, ab, i_ab, value);

#define perfo_2(bif, ab, _name, thr)  perfo_1(bif, ab, _name, thr)
#define perfo_3(bif, ab, _name, thr)  perfo_1(bif, ab, _name, thr)
#define perfo_4(bif, ab, _name, thr)

#include "Performance.def"
         }
         continue;

         param_error:
            CERR << "Bad macro format in file " << filename
                 << " line " << line << endl;
       }
}
//────────────────────────────────────────────────────────────────────────────
void
UserPreferences::set_threshold(cFunction_P fun, int ab, int i_ab,
                               ShapeItem threshold)
{
   if (fun == 0)    return;
   if (ab != i_ab)  return;

   if (ab == 1)   const_cast<Function *>(fun)->set_monadic_threshold(threshold);
   else           const_cast<Function *>(fun)->set_dyadic_threshold(threshold);
}
//════════════════════════════════════════════════════════════════════════════

