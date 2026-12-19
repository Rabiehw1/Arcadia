// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string>

inline std::string canonicalRegion(const std::string& tag)
{
	if (tag == "na" || tag == "us" || tag == "u" || tag == "north america" ||
	    tag == "ntsc-u" || tag == "ntsc-u/c") return "usa";
	if (tag == "jp" || tag == "jpn" || tag == "j" || tag == "ntsc-j") return "japan";
	if (tag == "eu" || tag == "eur" || tag == "e" || tag == "pal") return "europe";
	if (tag == "au" || tag == "aus") return "australia";
	if (tag == "kr" || tag == "kor") return "korea";
	if (tag == "br") return "brazil";
	if (tag == "tw") return "taiwan";
	if (tag == "cn") return "china";
	return tag;
}
