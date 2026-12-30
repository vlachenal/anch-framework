#!/bin/sh
# Check that the modules declare nothing in the global namespace.
#
# Usage: cmake/check-global-names.sh
#
# This script reads the headers (inc/, internal-inc/) and the sources (src/, utils/) of the modules. It fails when:
# - a class, a function or a variable is declared in the global namespace, where another library or an application can
#   have the same name. In the sources, main, the static declarations and the constants are accepted: they are not
#   visible from the other files;
# - a header has a using declaration, a using directive or an alias in the global namespace: every file which includes
#   the header would get it;
# - a C function (extern "C") has a name without the anch_ prefix.
# Declarations of C types ('struct sqlite3;') and definitions with a qualified name (members defined out of their
# class, 'template<> struct std::hash<anch::UUID>') are accepted.
#
# Declarations are read without compiler, so that every conditional branch is checked whatever the options are: each
# branch has to close the blocks that it opens.
set -eu

cd "$(dirname "$0")/.."

# anch-app is a work in progress, and no CMake file builds the GCC plugin of anch-ut
files=$(find anch-* \( -path 'anch-app' -o -name 'anch-ut-gcc-attr-plugin' \) -prune -o -type f \
  \( -name '*.hpp' -o -name '*.cpp' \) \( -path '*/inc/*' -o -path '*/internal-inc/*' -o -path '*/src/*' \
  -o -path '*/utils/*' \) -print | sort)

# shellcheck disable=SC2086 # one argument by file: their names have no space
awk '
  function report(message) {
    printf "%s:%d: %s: %s\n", file, start, message, substr(shown, 1, 100)
    errors++
  }

  # End of a file: when its blocks are not closed, some declarations have not been checked
  function finish() {
    if(file != "" && (depth || parens || linkage || skipped != "")) {
      start = last
      shown = "its blocks are not balanced"
      report("can not be checked")
    }
  }

  # Name declared by a function or a variable: last word before its parameters or its value
  function declared(text,    words, n) {
    while(gsub(/<[^<>]*>/, "", text)) { }
    gsub(/(decltype|noexcept|requires|explicit) *\([^()]*\)/, " ", text)
    sub(/[(={[].*/, "", text)
    n = split(text, words, /[ *&]+/)
    while(n > 1 && words[n] == "") n--
    return words[n]
  }

  # A pointer is constant when const follows its last star
  function constant(text) {
    if(text !~ /^const /) return 0
    sub(/[(={[].*/, "", text)
    return text !~ /\*/ || text ~ /\* *const [^*]*$/
  }

  # Declaration of the global namespace, ended by a semicolon or by the start of a block
  function check(text, block,    c, i, level, name) {
    gsub(/\[\[[^]]*\]\]|alignas *\([^()]*\)/, " ", text)
    gsub(/[ \t]+/, " ", text)
    gsub(/^ | $/, "", text)
    shown = text
    class = 0
    c = linkage || text ~ /^extern ""/
    sub(/^extern "" ?/, "", text)
    # Template parameters
    while(text ~ /^template ?</) {
      level = 0
      for(i = index(text, "<") ; i <= length(text) ; i++) {
        if(substr(text, i, 1) == "<") level++
        if(substr(text, i, 1) == ">" && --level == 0) break
      }
      text = substr(text, i + 1)
      sub(/^ /, "", text)
    }

    if(text == "" || text ~ /^(static_assert|template |extern template )/) return
    if(text ~ /^(inline )?namespace( |$)/ && block) return

    # Classes, and declarations of C types ("typedef struct pg_conn PGconn;")
    if(text ~ /^(typedef )?(class|struct|union|enum)( |$)/ && text !~ /[(=]/) {
      class = block
      sub(/^(typedef )?(class|struct|union|enum)( (class|struct))?( [A-Z0-9_]+_EXPORT)? ?/, "", text)
      if(block && text !~ /^[A-Za-z0-9_]+::/) report("class in the global namespace")
      return
    }

    if(text ~ /^(using|namespace|typedef) /) {
      if(header) report("using or alias in the global namespace of a header")
      return
    }
    if(!header && (text ~ /^((inline )?static|constexpr) / || constant(text))) return

    # Functions and variables ; an operator is qualified by what precedes its keyword
    name = declared(text)
    if(match(text, /(^|[^A-Za-z0-9_])operator([^A-Za-z0-9_]|$)/)) {
      name = (substr(text, RSTART, 1) == ":") ? "::operator" : "operator"
    }
    if(name ~ /::|^anch_/ || (name == "main" && !header)) return
    if(c) report("C function without the anch_ prefix")
    else report((text ~ /\(/ ? "function" : "variable") " in the global namespace")
  }

  FNR == 1 {
    finish()
    file = FILENAME
    header = (FILENAME ~ /\.hpp$/)
    depth = parens = linkage = directive = checked = closed = 0
    skipped = statement = ""
  }

  {
    last = FNR
    line = $0

    # Preprocessor directives, which can have several lines +
    if(skipped == "" && (directive || line ~ /^[ \t]*#/)) {
      directive = (line ~ /\\$/)
      next
    }
    # Preprocessor directives, which can have several lines -

    # Comments and literals are removed (skipped: end of the comment or of the raw string which is being read) +
    code = ""
    while(line != "") {
      if(skipped != "") {
        i = index(line, skipped)
        if(i == 0) break
        line = substr(line, i + length(skipped))
        skipped = ""
      } else if(match(line, /\/\/|\/\*|["\047]/)) {
        token = substr(line, RSTART, RLENGTH)
        code = code substr(line, 1, RSTART - 1)
        line = substr(line, RSTART + RLENGTH)
        if(token == "//") break
        if(token == "/*") {
          skipped = "*/"
          code = code " "
        } else if(token == "\"" && code ~ /(^|[^A-Za-z0-9_])(u8|u|U|L)?R$/) {
          i = index(line, "(")
          skipped = ")" substr(line, 1, i - 1) "\""
          line = substr(line, i + 1)
          code = code "\"\""
        } else if(token == "\"") {
          match(line, /^([^"\\]|\\.)*"?/)
          line = substr(line, RLENGTH + 1)
          code = code "\"\""
        } else if(code !~ /(^|[^A-Za-z0-9_])[0-9][0-9A-Fa-fxX]*$/) { # otherwise, separator of digits
          match(line, /^([^\047\\]|\\.)*\047?/)
          line = substr(line, RLENGTH + 1)
          code = code "0"
        }
      } else {
        code = code line
        line = ""
      }
    }
    # Comments and literals are removed -

    # Declarations of the global namespace +
    code = code " "
    while(code != "") {
      i = match(code, /[][{}();]/) ? RSTART : length(code)
      token = substr(code, i, 1)
      text = substr(code, 1, i - 1)
      code = substr(code, i + 1)
      if(depth == 0 && match(text token, /[^ \t]/)) {
        # After a block, a declaration goes on until the semicolon of a class, or with a punctuation mark: "}, _a{0} {"
        if(closed && !class && substr(text token, RSTART, 1) ~ /[A-Za-z_[}]/) {
          statement = ""
          checked = 0
        }
        closed = 0
        if(statement ~ /^[ \t]*$/) start = FNR
      }
      if(depth == 0) statement = statement text
      if(token == "{") {
        if(depth == 0 && parens == 0) {
          if(statement ~ /^[ \t]*extern ""[ \t]*$/) {
            linkage++
            statement = ""
            continue
          }
          if(!checked) check(statement, 1)
          checked = 1
        }
        depth++
      } else if(token == "}") {
        if(depth == 0) {
          linkage--
          statement = ""
        } else {
          depth--
          closed = (depth == 0 && parens == 0)
        }
      } else if(depth == 0) {
        if(token == ";" && parens == 0) {
          if(!checked) check(statement, 0)
          statement = ""
          checked = 0
        } else {
          statement = statement token
          if(token ~ /[([]/) parens++
          if(token ~ /[])]/) parens--
        }
      }
    }
    # Declarations of the global namespace -
  }

  END {
    finish()
    if(errors) print "Global namespace: " errors " error(s)"
    else print "Global namespace: OK (" ARGC - 1 " files)"
    exit (errors > 0)
  }' ${files}
