/*
  ANCH Framework: ANother C++ Hack is a C++ framework based on C++23 standard
  Copyright (C) 2026 Vincent Lachenal

  This file is part of ANCH Framework.

  ANCH Framework is free software: you can redistribute it and/or modify
  it under the terms of the GNU Lesser General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  ANCH Framework is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU Lesser General Public License for more details.

  You should have received a copy of the GNU Lesser General Public License
  along with ANCH Framework.  If not, see <https://www.gnu.org/licenses/>.
*/
/*
 * Scalars: types of the core schema, names of the fields, tags, styles
 */
#include "ut/unit.hpp"
#include "values.hpp"

using anch::yaml::ErrorCode;
using anch::yaml::EventType;
using anch::yaml::test::expect;
using anch::yaml::test::refuse;

/*!
 * Check the scalars and the names of a text, given as they are written
 *
 * \param yaml the text
 * \param expected the type and the text of each one, separated by spaces: "field:a number:007"
 */
void
expectRaw(std::string_view yaml, std::string_view expected) {
  anch::yaml::ReaderContext reader(yaml, {.raw_scalars = true});
  std::string found;
  while(reader.next() != EventType::END_STREAM) {
    switch(reader.event()) {
    case EventType::VNULL:
      found += " null:";
      break;
    case EventType::TRUE:
      found += " true:";
      break;
    case EventType::FALSE:
      found += " false:";
      break;
    case EventType::FIELD:
      found += " field:";
      break;
    case EventType::NUMBER:
      found += " number:";
      break;
    case EventType::STRING:
      found += " string:";
      break;
    default:
      anch::ut::assertThat(reader.text().empty(), "'{}': unexpected text '{}'", yaml, reader.text());
    }
    found += reader.text();
  }
  found.erase(0, 1);
  anch::ut::assertThat(found == expected, "'{}': '{}' expected, '{}' found", yaml, expected, found);
}

void
testTypes() {
  expect("- ~\n- null\n- Null\n- NULL\n-\n- # comment\n", "[null,null,null,null,null,null]");
  expect("[true, True, TRUE, false, False, FALSE]", "[true,true,true,false,false,false]");
  // Other writings are strings, YAML 1.1 booleans and dates too
  expect("[nULL, tRUE, fALSE, ~~, yes, No, on, OFF, y, n, =, <<]",
	 R"(["nULL","tRUE","fALSE","~~","yes","No","on","OFF","y","n","=","<<"])");
  expect("[2001-12-14, 1:30, 190:20:30, 1_000, 0b11, 1.2.3, 12e03x, 1 2]",
	 R"(["2001-12-14","1:30","190:20:30","1_000","0b11","1.2.3","12e03x","1 2"])");
  expect("['null', \"true\", '1', \"~\", '']", R"(["null","true","1","~",""])");
}

void
testNumbers() {
  expect("[0, -0, 1, -1, +1, 012, -012, 00, 1234567890123456789012345678901234567890]",
	 "[0,-0,1,-1,1,12,-12,0,1234567890123456789012345678901234567890]");
  // Digits are the ones of the document
  expect("[1.5, 1.50, 1., .5, -.5, +.5, 01.5, 1e3, 1E+3, 1.e3, .5e-3, -1.5E-10, 0.1000000000000000055511151231]",
	 "[1.5,1.50,1,0.5,-0.5,0.5,1.5,1e3,1E+3,1e3,0.5e-3,-1.5E-10,0.1000000000000000055511151231]");
  expect("[0x0, 0x1F, 0xff, 0x00ff, 0o0, 0o17, 0xFFFFFFFFFFFFFFFF, 0o1777777777777777777777]",
	 "[0,31,255,255,0,15,18446744073709551615,18446744073709551615]");
  // Larger than 64 bits: nearest double
  expect("[0x10000000000000000, 0x10000000000000801, 0o2000000000000000000000]",
	 "[18446744073709551616,18446744073709555712,18446744073709551616]");
  expect("0x1" + std::string(300, '0'), ".inf");
  expect("[.inf, +.Inf, -.INF, .nan, .NaN, .NAN]", "[.inf,.inf,-.inf,.nan,.nan,.nan]");
  expect("[0x, 0o, 0xG, 0o8, -0x1, +0o1, 1e, 1e+, .e3, ., +, +-1, 0X1, -.nan, +.nan, .iNF, .Nan, inf, nan]",
	 R"(["0x","0o","0xG","0o8","-0x1","+0o1","1e","1e+",".e3",".","+","+-1","0X1","-.nan","+.nan",".iNF",".Nan",)"
	 R"("inf","nan"])");
}

void
testNames() {
  expect("{1.50: a, 1e3: b, 0x10: c, true: d, ~: e, -0: f, 1e21: g, 1e-7: h, .inf: i, -.inf: j, .nan: k, 012: l}",
	 R"({"1.5":"a","1000":"b","16":"c","true":"d","":"e","0":"f","1e+21":"g","1e-7":"h","Infinity":"i",)"
	 R"("-Infinity":"j","NaN":"k","12":"l"})");
  expect("{123456789012345678901234567890: a, 1.0: b, 100000000000000000000.0: c, 0.000001: d, 123e-20: e}",
	 R"({"123456789012345678901234567890":"a","1":"b","100000000000000000000":"c","0.000001":"d","1.23e-18":"e"})");
  // Out of the range of doubles
  expect("{1.8e308: a, -1.8e308: b, 1e-400: c}", R"({"Infinity":"a","-Infinity":"b","0":"c"})");
  expect("{? 0." + std::string(400, '0') + "1 : a}", R"({"0":"a"})");
  expect("{? 1" + std::string(400, '0') + ".0 : a}", R"({"Infinity":"a"})");
  expect("{1e99999999999999999999: a, 1e-99999999999999999999: b}", R"({"Infinity":"a","0":"b"})");
  // Strings are not converted
  expect("{'1.50': a, \"~\": b, '': c, !!str 1.0: d}", R"({"1.50":"a","~":"b","":"c","1.0":"d"})");
  expect("{true: a, False: b, yes: c}", R"({"true":"a","false":"b","yes":"c"})");
}

void
testTags() {
  expect("- !!str 1\n- !!str\n- !!str true\n- !!int 12\n- !!int \"12\"\n- !!int 0x1F\n- !!float 1\n- !!float '1.5'\n",
	 R"(["1","","true",12,12,31,1,1.5])");
  expect("- !!float .inf\n- !!bool 'true'\n- !!null ''\n- !!null ~\n- !!null\n", "[.inf,true,null,null,null]");
  expect("!!str 1.50: a\n!!int \"2\": b\n", R"({"1.50":"a","2":"b"})");
  expect("- !<tag:yaml.org,2002:int> \"1\"\n- !!%69nt \"2\"\n", "[1,2]");
  // Collections
  expect("- !!map {a: 1}\n- !!seq [1]\n- ! [1]\n- !!map\n  a: 1\n- !!seq\n  - 1\n",
	 R"([{"a":1},[1],[1],{"a":1},[1]])");
  // Other tags: scalars are strings, tags of collections are ignored
  expect("- ! 12\n- !local 12\n- !!binary R0lG\n- !<tag:example.com,2000:x> 1\n- !!timestamp 2001-12-14\n- !local\n",
	 R"(["12","12","R0lG","1","2001-12-14",""])");
  expect("- !!set {a, b}\n- !!omap [a: 1]\n- !local {a: 1}\n", R"([{"a":null,"b":null},[{"a":1}],{"a":1}])");
  // Value which does not match its tag
  for(std::string_view text : {"!!int a", "!!int 1.5", "!!int 1e3", "!!int .inf", "!!int ''", "!!map a", "!!seq a"}) {
    refuse(text, "1:7");
  }
  refuse("!!float a", "1:9");
  refuse("!!bool 1", "1:8");
  refuse("!!null a", "1:8");
  refuse("- !!seq {}", "1:3");
  refuse("- !!map []", "1:3");
  refuse("- !!int {}", "1:3");
  // Invalid tags
  refuse("- !<> a", "1:3");
  refuse("- !<!> a", "1:3");
  refuse("- !<a a", "1:3");
  refuse("- !a!b c", "1:3"); // unknown handle
  refuse("- !!int!a c", "1:3");
  refuse("- !! c", "1:3");
  refuse("- !a%g0 c", "1:3");
  refuse("- !a%4", "1:3");
  refuse("- !a !b c", "1:6");
  refuse("- !a\n  !b c", "2:3");
  refuse("- !a\"b\"", "1:5");
}

void
testRaw() {
  const anch::yaml::MappingOptions raw{.raw_scalars = true};
  expectRaw("[~, null, Null, True, FALSE, false, yes]",
	    "null:~ null:null null:Null true:True false:FALSE false:false string:yes");
  expectRaw("-\n- ''\n- \"a\\x62\"\n- a\n  b\n", "null: string: string:ab string:a b");
  expectRaw("[007, +1, .5, 1., 1.50, 1E+3, -0, 0x1F, 0o17, +.Inf, .NaN]",
	    "number:007 number:+1 number:.5 number:1. number:1.50 number:1E+3 number:-0 number:0x1F number:0o17 "
	    "number:+.Inf number:.NaN");
  // Names
  expectRaw("{1.50: a, 0x10: b, True: c, null: d, ~: e}",
	    "field:1.50 string:a field:0x10 string:b field:True string:c field:null string:d field:~ string:e");
  expectRaw(": a", "field: string:a");
  expect("{1.5: a, 1.50: b, 'true': c, True: d}", R"({"1.5":"a","1.50":"b","true":"c","True":"d"})", raw);
  refuse("{1.50: a, '1.50': b}", "1:11", ErrorCode::DUPLICATED_FIELD, raw);
  // Tags: the type is checked, the text is kept
  expectRaw("[!!int 0x1F, !!int '012', !!float 1, !!bool 'True', !!null '', !!str 007, !local 007]",
	    "number:0x1F number:012 number:1 true:True null: string:007 string:007");
  refuse("!!int 1.5", "1:7", ErrorCode::INVALID_FORMAT, raw);
  // Aliases: value, name, in an array
  expectRaw("a: &a 007\n*a : *a\nb: &b [0x1F, True, ~]\nc: *b\n",
	    "field:a number:007 field:007 number:007 field:b number:0x1F true:True null:~ "
	    "field:c number:0x1F true:True null:~");
}

void
testPlain() {
  expect("a:  b \t c  \n", R"({"a":"b \t c"})");
  expect("http://example.com/a#b?c=d:e", R"("http://example.com/a#b?c=d:e")");
  expect("- a #b\n- a\t#b\n- a#b\n- a:b\n- a, [b] {c}\n", R"(["a","a","a#b","a:b","a, [b] {c}"])");
  expect("- -a\n- ?a\n- :a\n- --- a\n- a - b ? c\n- -\n- ''", R"(["-a","?a",":a","--- a","a - b ? c",[null],""])");
  expect("[a:b, c#d, e?f, -g, ?h, :i, j k]", R"(["a:b","c#d","e?f","-g","?h",":i","j k"])");
  // Lines
  expect("a\n b\n\n c\n  d\n", R"("a b\nc d")");
  expect("k: a\n  b\n\n\n  c\nl: d\n", R"({"k":"a b\n\nc","l":"d"})");
  expect("k: a\n  # comment\nl: d\n", R"({"k":"a","l":"d"})");
  expect("[a\n b, c\n\n d]", R"(["a b","c\nd"])");
  expect("- a\n - b\n", R"(["a - b"])");
  expect("a\n%b", R"("a %b")");
  // First character
  refuse("- @a", "1:3");
  refuse("- `a", "1:3");
  refuse("- %a", "1:3");
  refuse("- ]", "1:3");
  refuse("- , a", "1:3");
  refuse("[a, @b]", "1:5");
  // A comment ends the scalar
  refuse("k: a # comment\n  b\n", "2:3");
  refuse("k: a\n\t\n  b\n", "2:1");
}

void
testQuoted() {
  expect(R"('a ''b'' \n "c" # : {')", R"("a 'b' \\n \"c\" # : {")");
  expect("''", R"("")");
  expect("''''", R"("'")");
  expect("'a  \n\n  b  \n\tc'", R"("a\nb c")");
  expect(R"("\0\a\b\t\n\v\f\r\e\ \"\/\\\x41\u00e9\U0001F600")",
	 "\"\\u0000\\u0007\\b\\t\\n\\u000b\\f\\r\\u001b \\\"/\\\\A\u00e9\U0001F600\"");
  expect(R"("\N\_\L\P")", "\"\u0085\u00a0\u2028\u2029\"");
  expect(R"("\ud83d\ude00")", "\"\U0001F600\"");
  expect("\"\\\t\"", R"("\t")");
  // Lines
  expect("\"a  \n\n  b\"", R"("a\nb")");
  expect("\"a \\\n  b\\\n  \\ c\"", R"("a b c")");
  expect("\"a\\\n\n  b\"", R"("a\nb")");
  expect("\"a\\t\n  b\"", R"("a\t b")");
  expect("k: 'a\n  b'\nl: \"\n  c\n  \"", R"({"k":"a b","l":" c "})");
  // After the scalar
  expect("\"a\" #b", R"("a")");
  refuse("\"a\"#b", "1:4");
  refuse("'a' b", "1:5");
  // Errors
  refuse("k: 'a", "1:4");
  refuse("k: \"a", "1:4");
  refuse("\"a\\", "1:3");
  refuse("k: 'a\nb'", "2:1");
  refuse("k: \"a\nb\"", "2:1");
  refuse("k: \"a\n\tb\"", "2:2");
  refuse("k: \"a\n\t\n  b\"", "2:1");
  refuse("\"a\n--- b\"", "2:1");
  refuse("'a\n... '", "2:1");
  for(std::string_view text : {R"("\q")", R"("\x4")", R"("\xg0")", R"("\ud83d")", R"("\ud83d\u0041")", R"("\ud83dA")",
			       R"("\ude00")", R"("\U00110000")", R"("\U0000d800")", R"("\u12")", R"("\1")"}) {
    refuse(text, "1:2");
  }
}

void
testBlock() {
  expect("|\n a\n  b\n c\n", R"("a\n b\nc\n")");
  expect(">\n a\n b\n\n c\n  d\n e\n", R"("a b\nc\n d\ne\n")");
  expect(">\n\n a\n\n\n b\n", R"("\na\n\nb\n")");
  expect("|\n a \t\n", R"("a \t\n")");
  // Chomping
  expect("- |\n a\n\n- |-\n a\n\n- |+\n a\n\n- >+\n\n- |\n- >-\n", R"(["a\n","a","a\n\n","\n","",""])");
  expect("|\n a", R"("a\n")");
  expect("|-\n a", R"("a")");
  expect("|+\n a", R"("a\n")");
  expect("|", R"("")");
  // Indentation
  expect("|2\n    a\n   b\n", R"("  a\n b\n")");
  expect("k: |1-\n  a\n", R"({"k":" a"})");
  expect("k: |-1\n  a\n", R"({"k":" a"})");
  expect("--- |\na\n b\n...\n", R"("a\n b\n")");
  expect("- |\n  a\n # comment\n- b\n", R"(["a\n","b"])");
  expect("- |\n \n  \n  a\n", R"(["\n\na\n"])");
  expect("- | # comment\n  a # text\n", R"(["a # text\n"])");
  expect("|-\n \n \n...\n", R"("")");
  // Errors
  refuse("|x\n a", "1:2");
  refuse("|0\n a", "1:2");
  refuse("|12\n a", "1:3");
  refuse("|++\n a", "1:3");
  refuse("|#c\n a", "1:2");
  refuse("|\n   \n a\n", "2:4");
  refuse("k: |\n\ta", "2:1");
  refuse("|\n a\n\tb\n", "3:1");
  refuse("k: |\n  a\n b\n", "3:2");
}

void
anch::ut::setup(anch::ut::UnitTests& tests) {
  tests
    .name("AnCH YAML scalars")
    .description("Types, names, tags and styles of the scalars")
    .add("types", testTypes)
    .add("numbers", testNumbers)
    .add("names", testNames)
    .add("tags", testTags)
    .add("raw", testRaw)
    .add("plain", testPlain)
    .add("quoted", testQuoted)
    .add("block", testBlock);
}
