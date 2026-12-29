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
#pragma once

// Patterns with texts where they are found, and texts where they are not. The expected results are the ones of RegExp in
// Node 22, with the u flag, or without it for the patterns that this flag refuses.

#include <string_view>
#include <vector>

struct RegexCase {
  std::string_view pattern;
  std::vector<std::string_view> found;
  std::vector<std::string_view> notFound;
};

// Characters, classes, escape sequences +
inline const std::vector<RegexCase> CHARACTERS = {
  {R"(b)", {"b", "abc", "cab"}, {"", "a", "B"}},
  {R"(^.$)", {"a", "é", "€", "😀", " ", "\t"}, {"", "ab", "é ", "\n", "\r", "\u2028", "\u2029"}},
  {R"(^[^a]$)", {"b", "é", "😀", "\n"}, {"", "a", "bb"}},
  {R"(^[a-c]+$)", {"a", "abccba"}, {"", "d", "abdc", "A"}},
  {R"(^[a-a]$)", {"a"}, {"b", "-"}},
  {R"(^[m-pa-yb-c]$)", {"a", "c", "d", "o", "x"}, {"z", "-"}},
  {R"(^[à-ý]+$)", {"é", "çà"}, {"e", "É", "ÿ"}},
  {R"(^[😀-😎]$)", {"😀", "😅", "😎"}, {"😏", "a", "😀😀"}},
  {R"(^[^😀]$)", {"😁", "a"}, {"😀", ""}},
  {R"(^[-a]+$)", {"-", "a-a"}, {"b", ""}},
  {R"(^[a-]+$)", {"-", "a-a"}, {"b", ""}},
  {R"(^[a-c-e]+$)", {"b", "-", "e"}, {"d", ""}},
  {R"(^[+--]+$)", {"+", ",", "-"}, {".", "*"}},
  {R"(^[*.$^|()[{?]+$)", {"*", ".", "$", "^", "|", "(", ")", "[", "{", "?"}, {"a", "}", "\\"}},
  {R"([])", {}, {"", "a", "]"}},
  {R"([^])", {"a", "\n", "é"}, {""}},
  {R"(a[]|b)", {"b"}, {"a", "a]"}},
  {R"(^\d+$)", {"0", "1234567890"}, {"", "a", "١", "½"}},
  {R"(^\D+$)", {"a", "é", "١"}, {"", "1", "a1"}},
  {R"(^\w+$)", {"azAZ09_"}, {"", "é", "-", "a b"}},
  {R"(^\W+$)", {"é", "- ", "😀"}, {"", "a", "_"}},
  {R"(^\s$)", {" ", "\t", "\n", "\v", "\f", "\r", "\u00a0", "\u1680", "\u2000", "\u200a", "\u2028", "\u2029", "\u202f", "\u205f",
	       "\u3000", "\ufeff"}, {"", "a", "\u200b", "\u0085", "  "}},
  {R"(^\S+$)", {"a", "é", "\u200b"}, {"", " ", "a\u00a0"}},
  {R"(^[\d\s]+$)", {"1 2", "\u3000"}, {"", "a"}},
  {R"(^[^\d\s]+$)", {"a", "é"}, {"", "1", " "}},
  {R"(^[\D]$)", {"a"}, {"1"}},
  {R"(^[^\D]$)", {"1"}, {"a"}},
  {R"(^[\s\S]*$)", {"", "a\nb", "é😀"}, {}},
  {R"(^\f\n\r\t\v$)", {"\f\n\r\t\v"}, {"fnrtv"}},
  {R"(^\x41\u0042\u{43}\u{1F600}$)", {"ABC😀"}, {"ABC", "x41"}},
  {R"(^\ud83d\ude00$)", {"😀"}, {"", "😁"}},
  {R"(^[\ud83d\ude00-\ud83d\ude02]$)", {"😀", "😁", "😂"}, {"😃", ""}},
  {R"(^[\ud83d\u0061\udc00]$)", {"a"}, {"", "😀"}},
  {R"(^[\ud83d\u{61}\udc00]$)", {"a"}, {"", "😀"}},
  {R"([\ud800-\udfff])", {}, {"", "a", "😀"}},
  {R"(\ud83d)", {}, {"", "😀"}},
  {R"(^\cA\cz$)", {"\x01\x1a"}, {"A", "cAcz"}},
  {R"(^[\b]$)", {"\b"}, {"b", ""}},
  {R"(^\.\*\+\?\(\)\[\]\{\}\|\\\/\^\$$)", {".*+?()[]{}|\\/^$"}, {""}},
  {R"(^[\]\\\-]+$)", {"]\\-"}, {"[", ""}},
  {R"(^a\.b$)", {"a.b"}, {"acb", "a..b"}},
  {R"(^é+$)", {"é", "ééé"}, {"e", ""}},
  {R"(^[\u0000-\u007f]+$)", {"abc", "\x7f"}, {"é", "aé"}},
  {R"(^[\u0080]$)", {"\u0080"}, {"\x7f", "\u0081"}},
  {R"(^[\u{0}-\u{10FFFF}]$)", {"a", "\U0010ffff", "\ue000"}, {"", "ab"}},
};
// Characters, classes, escape sequences -

// Writings which the u flag refuses +
inline const std::vector<RegexCase> TOLERATED = {
  {R"(^\_\@\-\#\!\,\'\"\:\;\=\%\&\~\`\<\> $)", {"_@-#!,'\":;=%&~`<> "}, {"\\_"}},
  {R"(^\é\😀$)", {"é😀"}, {"", "é"}},
  {R"(^[\_\@]+$)", {"_@"}, {"\\", ""}},
  {R"(^{a}$)", {"{a}"}, {"a", ""}},
  {R"(^a{$)", {"a{"}, {"a", ""}},
  {R"(^a{b}$)", {"a{b}"}, {"ab"}},
  {R"(^a{1$)", {"a{1"}, {"a"}},
  {R"(^a{1,$)", {"a{1,"}, {"a"}},
  {R"(^{+}*$)", {"{{}}", "{"}, {"", "}"}},
  {R"(^]$)", {"]"}, {"", "[]"}},
  {R"(^[[::]]$)", {"[]", ":]"}, {"[", ":", "a]"}},
  {R"(^[[:a:b]$)", {"[", ":", "a", "b"}, {"]", ""}},
  {R"(^[\w-.]+$)", {"a-b.c"}, {"a b", ""}},
  {R"(^[.-\w]+$)", {"a-b.c"}, {"a b", ""}},
  {R"(^[\d-a-z]+$)", {"1a-z"}, {"b", ""}},
  {R"(^(?=a)*b$)", {"b"}, {"ab"}},
  {R"(^(?!a)+b$)", {"b"}, {"ab"}},
};
// Writings which the u flag refuses -

// Groups, choices, quantifiers +
inline const std::vector<RegexCase> GROUPS = {
  {R"()", {"", "a"}, {}},
  {R"(^$)", {""}, {"a", "\n"}},
  {R"(^(ab)+$)", {"ab", "abab"}, {"", "aba", "a"}},
  {R"(^(?:ab)*$)", {"", "abab"}, {"a", "aba"}},
  {R"(^(?<first>a)(?<$2_é>b)$)", {"ab"}, {"a", "ba"}},
  {R"(^(a|b|)c$)", {"ac", "bc", "c"}, {"abc", ""}},
  {R"(^(|a)$)", {"", "a"}, {"b", "aa"}},
  {R"(a|b|c)", {"xxbxx", "c"}, {"", "xyz"}},
  {R"(^a|b$)", {"ax", "xb", "ab"}, {"xa", "bx", ""}},
  {R"(^(a|ab)(c|bcd)(d*)$)", {"abcd", "acd", "abc"}, {"ab", "abd"}},
  {R"(^((a|b)*c)?d$)", {"d", "cd", "abacd"}, {"abd", "abc"}},
  {R"(^a?$)", {"", "a"}, {"aa", "b"}},
  {R"(^a{0}b$)", {"b"}, {"ab"}},
  {R"(^a{3}$)", {"aaa"}, {"aa", "aaaa", ""}},
  {R"(^a{2,}$)", {"aa", "aaaaa"}, {"a", ""}},
  {R"(^a{1,3}$)", {"a", "aa", "aaa"}, {"", "aaaa"}},
  {R"(^a{0,2}$)", {"", "a", "aa"}, {"aaa"}},
  {R"(^(a{1,2}){2}$)", {"aa", "aaa", "aaaa"}, {"a", "aaaaa"}},
  {R"(^(a{2}){1,2}$)", {"aa", "aaaa"}, {"a", "aaa", "aaaaa"}},
  {R"(^(ab?){2,3}$)", {"aa", "abab", "aba", "abaab"}, {"a", "aaaa", "abb"}},
  {R"(^(a*)*$)", {"", "aaa"}, {"b", "ab"}},
  {R"(^(a*)+$)", {"", "aaa"}, {"b", "ab"}},
  {R"(^(a+|b)*c$)", {"c", "aabac"}, {"", "aab"}},
  {R"(^(a?b?){2}$)", {"", "abab", "ba", "aab"}, {"ababa", "bbb"}},
  {R"(^(){3}a$)", {"a"}, {"", "aa"}},
  {R"(^a*?b+?c??$)", {"b", "aabbc", "bc"}, {"a", "ac", "bcc"}},
  {R"(^.*$)", {"", "abc", "é"}, {"a\nb", "\n"}},
  {R"(^(..)*$)", {"", "éa", "😀😀"}, {"a", "éaé"}},
  {R"(a.*b.*c)", {"abc", "xa-b--cx"}, {"acb", "ab", "a\nbc"}},
  {R"([0-9]{2}:[0-9]{2})", {"at 12:34.", "012:345"}, {"1:23", "12:3"}},
};
// Groups, choices, quantifiers -

// Positions, lookahead and lookbehind assertions +
inline const std::vector<RegexCase> CONDITIONS = {
  {R"(^a)", {"a", "ab"}, {"ba", "\na"}},
  {R"(a$)", {"a", "ba"}, {"ab", "a\n"}},
  {R"(^^a$$)", {"a"}, {"aa"}},
  {R"($)", {"", "a"}, {}},
  {R"($|b)", {"", "a", "ba"}, {}},
  {R"((?=^)a)", {"a", "ab"}, {"ba", ""}},
  {R"((?=^|b)[ab])", {"a", "b", "cb"}, {"ca", "c"}},
  {R"(a(?<=$))", {"a", "ba"}, {"ab", ""}},
  {R"([ab](?<=$|b))", {"a", "b", "bc"}, {"ac", "c"}},
  {R"(a^b)", {}, {"ab", "a\nb"}},
  {R"((^|,)a(,|$))", {"a", "b,a", "a,b", "b,a,b"}, {"ba", "ab", "b,ab"}},
  {R"((^a|b)c)", {"ac", "xbc"}, {"xac", "c"}},
  {R"((^)*a)", {"a", "ba"}, {"", "b"}},
  {R"((^a$)+)", {"a"}, {"aa", ""}},
  {R"(\ba\b)", {"a", "a b", "b-a", "é a", "éa"}, {"ab", "ba", "a_"}},
  {R"(\b1\b)", {"1", "a 1"}, {"a1", "12", "1Z", "_1"}},
  {R"(\Ba)", {"ba", "_a", "0a", "Za"}, {"a", "b a", "éa"}},
  {R"(\b)", {"a", " a"}, {"", " ", "é"}},
  {R"(^\B$)", {""}, {"a"}},
  {R"(a(?=b))", {"ab", "aab"}, {"a", "ac", "ba"}},
  {R"(a(?!b))", {"a", "ac", "aba"}, {"ab", ""}},
  {R"((?<=a)b)", {"ab", "cab"}, {"b", "cb", "ba"}},
  {R"((?<!a)b)", {"b", "cb", "abb"}, {"ab", ""}},
  {R"((?<=^a)b)", {"ab", "abab"}, {"aab", "b"}},
  {R"(a(?=b$))", {"ab", "acab"}, {"abc", "a"}},
  {R"((?=a)b)", {}, {"ab", "b"}},
  {R"(^(?=.*\d)(?=.*[a-z])(?=.*[A-Z]).{4,}$)", {"aB3d", "3Bdééé"}, {"aB3", "abc1", "ABC1", "aBcd", ""}},
  {R"(^(?!.*--)[a-z-]+$)", {"a-b-c", "-"}, {"a--b", "--", ""}},
  {R"(^(?!-)[a-z-]{1,5}(?<!-)$)", {"a", "a-b"}, {"-a", "a-", "-", "abcdef"}},
  {R"(^(?:(?!ab).)*$)", {"", "ba", "acb"}, {"ab", "xxabxx"}},
  {R"(^(?:.(?<!ab))*$)", {"", "ba", "acb"}, {"ab", "xxabxx"}},
  {R"((?=a(?=b(?=c)))a)", {"abc"}, {"ab", "acb"}},
  {R"((?=a(?!b))a)", {"a", "abac"}, {"ab"}},
  {R"((?<=a(?<=b(?<=c)a)))", {}, {"cba", "abc"}},
  {R"((?<=(?<=(?<=c)b)a)$)", {"cba"}, {"ba", "ca", "cb"}},
  {R"((?<=a(?=b)).c)", {"abc"}, {"acc", "bbc"}},
  {R"((?<=a(?=b).)c)", {"abc"}, {"acc", "bbc"}},
  {R"((?=(?<=a)b)b)", {"ab"}, {"b", "bb"}},
  {R"((?<=\b)a(?=\b))", {"a", "-a-"}, {"ab", "ba"}},
  {R"((?<=a*)b)", {"b", "aab"}, {"a"}},
  {R"((?<=(a|bc){2})d)", {"aad", "abcd", "bcbcd", "bcad"}, {"ad", "bcd", "cad"}},
  {R"((?<!^)a)", {"ba", "aa"}, {"a", "ab"}},
  {R"((?:(?=a)a){2}b)", {"aab"}, {"ab", ""}},
  {R"((?:(?=a)){0}b)", {"b"}, {"a"}},
  {R"((?!))", {}, {"", "a"}},
  {R"((?=))", {"", "a"}, {}},
  {R"((?<=é)😀(?=é))", {"é😀é"}, {"😀é", "é😀", "e😀e"}},
};
// Positions, lookahead and lookbehind assertions -

// Patterns of applications +
inline const std::vector<RegexCase> USUAL = {
  {R"(^[0-9]{5}$)", {"75001"}, {"7500", "750011", "7500a", "75001\n"}},
  {R"(^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$)", {"4a1b5c2d-3e4f-4a5b-8c6d-7e8f9a0b1c2d"},
   {"4a1b5c2d-3e4f-4a5b-8c6d-7e8f9a0b1c2", "4A1B5C2D-3E4F-4A5B-8C6D-7E8F9A0B1C2D", ""}},
  {R"(^[^@\s]+@[^@\s]+\.[a-z]{2,}$)", {"john.doe@example.com", "é@example.fr"}, {"john", "a@b", "a b@c.fr", "a@b@c.fr"}},
  {R"(^[a-zA-Z0-9._%+-]+@[a-zA-Z0-9.-]+\.[a-zA-Z]{2,}$)", {"john.doe+tag@mail.example.com"}, {"é@example.fr", "a@b.c"}},
  {R"(^\+?[0-9 ]{6,20}$)", {"+33 1 23 45 67 89", "0123456789"}, {"12345", "+33-1-23-45", "++331234"}},
  {R"(^\d{4}-(0[1-9]|1[0-2])-(0[1-9]|[12]\d|3[01])$)", {"2026-12-28"}, {"2026-13-01", "2026-12-32", "2026-1-1"}},
  {R"(^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}(\.\d+)?(Z|[+-]\d{2}:\d{2})$)", {"2026-12-28T20:54:42Z", "2026-12-28T20:54:42.5+01:00"},
   {"2026-12-28T20:54:42", "2026-12-28 20:54:42Z", "2026-12-28T20:54:42.Z"}},
  {R"(^(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)(?:-((?:0|[1-9]\d*|\d*[a-zA-Z-][0-9a-zA-Z-]*)(?:\.(?:0|[1-9]\d*|\d*[a-zA-Z-][0-9a-zA-Z-]*))*))?$)",
   {"0.5.0", "1.20.3-rc.1", "1.0.0-x-y.2"}, {"1.0", "01.0.0", "1.0.0-", "1.0.0-01"}},
  {R"(^((25[0-5]|2[0-4]\d|1\d\d|[1-9]?\d)(\.(?!$)|$)){4}$)", {"192.168.100.254", "0.0.0.0"}, {"256.1.1.1", "1.1.1", "1.1.1.1.", "1.1.1.01"}},
  {R"(^([a-z0-9]|[a-z0-9][a-z0-9-]{0,61}[a-z0-9])(\.([a-z0-9]|[a-z0-9][a-z0-9-]{0,61}[a-z0-9]))*$)", {"a", "www.example.com", "a-b.c"},
   {"-a.com", "a-.com", "a..b", ""}},
  {R"(^arn:aws[a-z-]*:iam::\d{12}:role/[a-zA-Z0-9+=,.@_/-]+$)", {"arn:aws:iam::123456789012:role/my-role", "arn:aws-cn:iam::123456789012:role/a/b"},
   {"arn:aws:iam::123:role/my-role", "arn:aws:iam::123456789012:user/me"}},
  {R"(^(EUR|USD|GBP|CHF|JPY)$)", {"EUR", "JPY"}, {"EURO", "eur", ""}},
  {R"(^[a-z0-9]+(?:[._-][a-z0-9]+)*$)", {"my-resource_name.2026"}, {"-a", "a-", "a--b"}},
  {R"(^#([0-9a-fA-F]{3}|[0-9a-fA-F]{6})$)", {"#fff", "#00aaFF"}, {"#ff", "#fffff", "fff"}},
  {R"(^(?:[A-Za-z0-9+/]{4})*(?:[A-Za-z0-9+/]{2}==|[A-Za-z0-9+/]{3}=)?$)", {"", "aGVsbG8=", "YQ=="}, {"a", "aGVsbG8", "====", "aGVsbG8=="}},
  {R"(^(https?|ftp)://[^\s/$.?#].[^\s]*$)", {"https://example.com/a?b=c", "ftp://a.b"}, {"//example.com", "http:// a.b", "mailto:a@b.c"}},
  {R"(^[a-z]{2}(-[A-Z]{2})?$)", {"fr", "fr-FR"}, {"FR", "fr-fr", "fra"}},
  {R"(^(?!\s)[^<>]{1,20}(?<!\s)$)", {"John Doe", "é"}, {" John", "John ", "a<b", "aaaaaaaaaaaaaaaaaaaaa"}},
  {R"(\S)", {"a", " a "}, {"", " \t\n"}},
  {R"(^\{\{[^{}]+\}\}$)", {"{{name}}"}, {"{name}", "{{}}"}},
};
// Patterns of applications -
