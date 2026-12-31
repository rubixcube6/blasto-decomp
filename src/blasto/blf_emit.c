/* blf_emit.c: draws the coloured faces of the models; blf_emit_gt3.c draws those with a texture. */
#include <stdlib.h>	/* ABS (through abs.h) */
#include "blasto.h"	/* the shared types and declarations */
#include <libetc.h>	/* getScratchAddr */
#include "../engine/gte.h"	/* gte_*: the GTE's commands as inline instructions */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

/* The arc cosine as an angle, 4095 for half a turn: arc_cosines[i] is (int)(4095 * acos(2 * i / 1023.0 - 1) / pi). For draw_env_mapped (mesh.c). */
short arc_cosines[1024] = {
	4095, 4013, 3979, 3953, 3931, 3912, 3895, 3879, 3864, 3850, 3836, 3824, 3812, 3800, 3789, 3778,
	3768, 3757, 3748, 3738, 3729, 3720, 3711, 3702, 3694, 3685, 3677, 3669, 3661, 3653, 3646, 3638,
	3631, 3624, 3617, 3610, 3603, 3596, 3589, 3582, 3576, 3569, 3563, 3556, 3550, 3544, 3537, 3531,
	3525, 3519, 3513, 3507, 3502, 3496, 3490, 3484, 3479, 3473, 3468, 3462, 3457, 3451, 3446, 3441,
	3435, 3430, 3425, 3420, 3415, 3410, 3405, 3400, 3395, 3390, 3385, 3380, 3375, 3370, 3365, 3360,
	3356, 3351, 3346, 3342, 3337, 3332, 3328, 3323, 3318, 3314, 3309, 3305, 3300, 3296, 3292, 3287,
	3283, 3278, 3274, 3270, 3266, 3261, 3257, 3253, 3249, 3244, 3240, 3236, 3232, 3228, 3224, 3219,
	3215, 3211, 3207, 3203, 3199, 3195, 3191, 3187, 3183, 3179, 3175, 3171, 3167, 3164, 3160, 3156,
	3152, 3148, 3144, 3140, 3137, 3133, 3129, 3125, 3122, 3118, 3114, 3110, 3107, 3103, 3099, 3096,
	3092, 3088, 3085, 3081, 3077, 3074, 3070, 3066, 3063, 3059, 3056, 3052, 3049, 3045, 3042, 3038,
	3035, 3031, 3028, 3024, 3021, 3017, 3014, 3010, 3007, 3003, 3000, 2996, 2993, 2990, 2986, 2983,
	2979, 2976, 2973, 2969, 2966, 2963, 2959, 2956, 2953, 2949, 2946, 2943, 2940, 2936, 2933, 2930,
	2926, 2923, 2920, 2917, 2913, 2910, 2907, 2904, 2901, 2897, 2894, 2891, 2888, 2885, 2881, 2878,
	2875, 2872, 2869, 2866, 2862, 2859, 2856, 2853, 2850, 2847, 2844, 2841, 2837, 2834, 2831, 2828,
	2825, 2822, 2819, 2816, 2813, 2810, 2807, 2804, 2801, 2797, 2794, 2791, 2788, 2785, 2782, 2779,
	2776, 2773, 2770, 2767, 2764, 2761, 2758, 2755, 2752, 2749, 2746, 2744, 2741, 2738, 2735, 2732,
	2729, 2726, 2723, 2720, 2717, 2714, 2711, 2708, 2705, 2702, 2700, 2697, 2694, 2691, 2688, 2685,
	2682, 2679, 2676, 2674, 2671, 2668, 2665, 2662, 2659, 2656, 2653, 2651, 2648, 2645, 2642, 2639,
	2636, 2634, 2631, 2628, 2625, 2622, 2619, 2617, 2614, 2611, 2608, 2605, 2603, 2600, 2597, 2594,
	2591, 2589, 2586, 2583, 2580, 2578, 2575, 2572, 2569, 2566, 2564, 2561, 2558, 2555, 2553, 2550,
	2547, 2544, 2542, 2539, 2536, 2533, 2531, 2528, 2525, 2523, 2520, 2517, 2514, 2512, 2509, 2506,
	2504, 2501, 2498, 2495, 2493, 2490, 2487, 2485, 2482, 2479, 2476, 2474, 2471, 2468, 2466, 2463,
	2460, 2458, 2455, 2452, 2450, 2447, 2444, 2442, 2439, 2436, 2434, 2431, 2428, 2426, 2423, 2420,
	2418, 2415, 2412, 2410, 2407, 2404, 2402, 2399, 2396, 2394, 2391, 2389, 2386, 2383, 2381, 2378,
	2375, 2373, 2370, 2367, 2365, 2362, 2360, 2357, 2354, 2352, 2349, 2347, 2344, 2341, 2339, 2336,
	2333, 2331, 2328, 2326, 2323, 2320, 2318, 2315, 2313, 2310, 2307, 2305, 2302, 2300, 2297, 2294,
	2292, 2289, 2287, 2284, 2281, 2279, 2276, 2274, 2271, 2268, 2266, 2263, 2261, 2258, 2256, 2253,
	2250, 2248, 2245, 2243, 2240, 2238, 2235, 2232, 2230, 2227, 2225, 2222, 2220, 2217, 2214, 2212,
	2209, 2207, 2204, 2202, 2199, 2196, 2194, 2191, 2189, 2186, 2184, 2181, 2178, 2176, 2173, 2171,
	2168, 2166, 2163, 2161, 2158, 2155, 2153, 2150, 2148, 2145, 2143, 2140, 2138, 2135, 2132, 2130,
	2127, 2125, 2122, 2120, 2117, 2115, 2112, 2109, 2107, 2104, 2102, 2099, 2097, 2094, 2092, 2089,
	2087, 2084, 2081, 2079, 2076, 2074, 2071, 2069, 2066, 2064, 2061, 2058, 2056, 2053, 2051, 2048,
	2046, 2043, 2041, 2038, 2036, 2033, 2030, 2028, 2025, 2023, 2020, 2018, 2015, 2013, 2010, 2007,
	2005, 2002, 2000, 1997, 1995, 1992, 1990, 1987, 1985, 1982, 1979, 1977, 1974, 1972, 1969, 1967,
	1964, 1962, 1959, 1956, 1954, 1951, 1949, 1946, 1944, 1941, 1939, 1936, 1933, 1931, 1928, 1926,
	1923, 1921, 1918, 1916, 1913, 1910, 1908, 1905, 1903, 1900, 1898, 1895, 1892, 1890, 1887, 1885,
	1882, 1880, 1877, 1874, 1872, 1869, 1867, 1864, 1862, 1859, 1856, 1854, 1851, 1849, 1846, 1844,
	1841, 1838, 1836, 1833, 1831, 1828, 1826, 1823, 1820, 1818, 1815, 1813, 1810, 1807, 1805, 1802,
	1800, 1797, 1794, 1792, 1789, 1787, 1784, 1781, 1779, 1776, 1774, 1771, 1768, 1766, 1763, 1761,
	1758, 1755, 1753, 1750, 1747, 1745, 1742, 1740, 1737, 1734, 1732, 1729, 1727, 1724, 1721, 1719,
	1716, 1713, 1711, 1708, 1705, 1703, 1700, 1698, 1695, 1692, 1690, 1687, 1684, 1682, 1679, 1676,
	1674, 1671, 1668, 1666, 1663, 1660, 1658, 1655, 1652, 1650, 1647, 1644, 1642, 1639, 1636, 1634,
	1631, 1628, 1626, 1623, 1620, 1618, 1615, 1612, 1609, 1607, 1604, 1601, 1599, 1596, 1593, 1590,
	1588, 1585, 1582, 1580, 1577, 1574, 1571, 1569, 1566, 1563, 1561, 1558, 1555, 1552, 1550, 1547,
	1544, 1541, 1539, 1536, 1533, 1530, 1528, 1525, 1522, 1519, 1516, 1514, 1511, 1508, 1505, 1503,
	1500, 1497, 1494, 1491, 1489, 1486, 1483, 1480, 1477, 1475, 1472, 1469, 1466, 1463, 1460, 1458,
	1455, 1452, 1449, 1446, 1443, 1441, 1438, 1435, 1432, 1429, 1426, 1423, 1420, 1418, 1415, 1412,
	1409, 1406, 1403, 1400, 1397, 1394, 1392, 1389, 1386, 1383, 1380, 1377, 1374, 1371, 1368, 1365,
	1362, 1359, 1356, 1353, 1350, 1348, 1345, 1342, 1339, 1336, 1333, 1330, 1327, 1324, 1321, 1318,
	1315, 1312, 1309, 1306, 1303, 1300, 1297, 1293, 1290, 1287, 1284, 1281, 1278, 1275, 1272, 1269,
	1266, 1263, 1260, 1257, 1253, 1250, 1247, 1244, 1241, 1238, 1235, 1232, 1228, 1225, 1222, 1219,
	1216, 1213, 1209, 1206, 1203, 1200, 1197, 1193, 1190, 1187, 1184, 1181, 1177, 1174, 1171, 1168,
	1164, 1161, 1158, 1154, 1151, 1148, 1145, 1141, 1138, 1135, 1131, 1128, 1125, 1121, 1118, 1115,
	1111, 1108, 1104, 1101, 1098, 1094, 1091, 1087, 1084, 1080, 1077, 1073, 1070, 1066, 1063, 1059,
	1056, 1052, 1049, 1045, 1042, 1038, 1035, 1031, 1028, 1024, 1020, 1017, 1013, 1009, 1006, 1002,
	998, 995, 991, 987, 984, 980, 976, 972, 969, 965, 961, 957, 954, 950, 946, 942,
	938, 934, 930, 927, 923, 919, 915, 911, 907, 903, 899, 895, 891, 887, 883, 879,
	875, 870, 866, 862, 858, 854, 850, 845, 841, 837, 833, 828, 824, 820, 816, 811,
	807, 802, 798, 794, 789, 785, 780, 776, 771, 766, 762, 757, 752, 748, 743, 738,
	734, 729, 724, 719, 714, 709, 704, 699, 694, 689, 684, 679, 674, 669, 664, 659,
	653, 648, 643, 637, 632, 626, 621, 615, 610, 604, 598, 592, 587, 581, 575, 569,
	563, 557, 550, 544, 538, 531, 525, 518, 512, 505, 498, 491, 484, 477, 470, 463,
	456, 448, 441, 433, 425, 417, 409, 400, 392, 383, 374, 365, 356, 346, 337, 326,
	316, 305, 294, 282, 270, 258, 244, 230, 215, 199, 182, 163, 141, 115, 81, 0
};

MATRIX unit_matrix = {{{4096, 0, 0}, {0, 4096, 0}, {0, 0, 4096}}, {0, 0, 0}};	/* turns and moves nothing */
/* The sizes of the primitives, by kind of face; nothing reads them. */
int primitive_sizes[18] = {
	sizeof(POLY_F3), sizeof(POLY_G3), sizeof(POLY_FT3), sizeof(POLY_GT3),
	sizeof(POLY_F4), sizeof(POLY_G4), sizeof(POLY_FT4), sizeof(POLY_GT4),
	sizeof(POLY_FT3), sizeof(POLY_GT3), sizeof(POLY_FT4), sizeof(POLY_GT4),
	sizeof(POLY_FT3), sizeof(POLY_GT3), sizeof(POLY_FT4), sizeof(POLY_GT4),
	sizeof(POLY_GT3), sizeof(POLY_GT3)
};

/* Never written; nothing calls them.  Most likely one for each kind of face that no level and no model has: the others are after
   blf_emit_g3 and in blf_floor.c. */
void blf_emit_unfinished_1(void) {}
void blf_emit_unfinished_2(void) {}

/* Draws the faces with a colour for each corner that a model holds (`cell` stands for it: entity_faces_draw), as much of
   them as lies between the two heights of model_part, both relative to the model.  A face that crosses one of them is cut:
   with one corner inside, the other two are moved along their sides to the height; with two inside, the rest is a
   quadrilateral, drawn as two triangles. */
void blf_emit_g3(LevelCell *cell, int unused_argument)
{
	SVECTOR corners[3], turned[3];	/* of the cut face; as the view has them */
	int order[3];		/* the corner that is outside, then the other two */
	POLY_G3 whole;		/* only its colours, for both triangles */
	int part[3];		/* of a side, that is cut off: 4096 is all of it */
	ColouredFace *face;
	int x, y, z;
	CVECTOR *whole_colours, *first_colours = 0;
	int distance, count;
	POLY_G3 *primitive;
	CVECTOR *colours, *colour, *other;
	int side, inside /* a bit for each corner */, inside_count, corner, depth;
	int number;		/* of a corner; before the loops and behind them also what depth is for the two triangles */

	face = (ColouredFace *)(cell->data + 1);
	distance = fog_near_dist;
	for (count = cell->faces.coloured_count; count > 0; count--, face++) {
		side = -1;	/* 0: it crosses model_part.low, the upper end, 1: model_part.high, the lower end */
		gte_ldv3c(&face->x0);
		gte_rtpt();
		gte_stsz3c(getScratchAddr(4));
		if (CORNER_DEPTH(0) < 128)
			continue;
		if (face->y0 >= model_part.low && face->y1 >= model_part.low && face->y2 >= model_part.low) {
			if (face->y0 <= model_part.high && face->y1 <= model_part.high && face->y2 <= model_part.high) {
				gte_nclip();
				gte_stopz(getScratchAddr(2));
				if (TURN <= 0)
					continue;
				primitive = (POLY_G3 *)NextPrimitive;
				setPolyG3((POLY_G3 *)NextPrimitive);
				NextPrimitive += sizeof(POLY_G3);
				gte_stsxy3_g3(primitive);
				gte_avsz3();
				gte_stotz(getScratchAddr(1));
				number = 376 - (primitive->y0 + primitive->y1 + primitive->y2);
				number = SCREEN_DEPTH + (ABS(number) >> 2);
				number += (face->farther_back & 0xF) * 32;
				AWAY = SCREEN_DEPTH * 4 - distance;
				if (AWAY < -1728) {
					WORD(primitive->r0) = WORD(face->colours[0]);
					WORD(primitive->r1) = WORD(face->colours[1]);
					WORD(primitive->r2) = WORD(face->colours[2]);
					addPrim(FrameOt + (number >> 1 & 2047), primitive);
					continue;
				}
				addPrim(FrameOt + (number >> 1 & 2047), primitive);
				FADE_COLOURS(primitive, face, number);
				continue;
			}
			side = 1;
			if (face->y0 > model_part.high + 1728)
				continue;
			inside = 0;
			inside_count = 0;
			if (face->y0 < model_part.high) {
				inside = 1;
				inside_count = 1;
			}
			if (face->y1 < model_part.high) {
				inside += 2;
				inside_count++;
			}
			if (face->y2 < model_part.high) {
				inside += 4;
				inside_count++;
			}
		} else {
			side = 0;
			if (face->y0 < model_part.low - 1728)
				continue;
			inside = 0;
			inside_count = 0;
			if (face->y0 > model_part.low) {
				inside = 1;
				inside_count = 1;
			}
			if (face->y1 > model_part.low) {
				inside += 2;
				inside_count++;
			}
			if (face->y2 > model_part.low) {
				inside += 4;
				inside_count++;
			}
		}
		if (side < 0 || inside_count == 0)
			continue;
		corners[0] = *(SVECTOR *)&face->x0;
		corners[1] = *(SVECTOR *)&face->x1;
		corners[2] = *(SVECTOR *)&face->x2;
		if (inside_count == 1) {
			corner = inside >> 1;
			x = corners[corner].vx;
			y = corners[corner].vy;
			z = corners[corner].vz;
			for (number = 0; number < 3; number++)
				if (number != corner) {
					if (side == 1)
						part[number] = (corners[number].vy - model_part.high << 12) / (corners[number].vy - y | 1);
					else
						part[number] = (model_part.low - corners[number].vy << 12) / (y - corners[number].vy | 1);
					corners[number].vx -= (corners[number].vx - x) * part[number] / 4096;
					corners[number].vz -= (corners[number].vz - z) * part[number] / 4096;
					corners[number].vy = (&model_part.low)[side];
				}
			gte_ldv0(&corners[0]);
			gte_rtv0tr();
			gte_stsv(&corners[0]);
			gte_ldv0(&corners[1]);
			gte_rtv0tr();
			gte_stsv(&corners[1]);
			gte_ldv0(&corners[2]);
			gte_rtv0tr();
			gte_stsv(&corners[2]);
			gte_ldv3c(corners);
			PushMatrix();
			SetRotMatrix(&unit_matrix);
			SetTransMatrix(&unit_matrix);
			gte_rtpt();
			gte_nclip();
			gte_stopz(getScratchAddr(2));
			if (TURN > 0) {
				primitive = (POLY_G3 *)NextPrimitive;
				setPolyG3((POLY_G3 *)NextPrimitive);
				NextPrimitive += sizeof(POLY_G3);
				gte_stsxy3_g3(primitive);
				colours = (CVECTOR *)&primitive->r0;
				other = &colours[corner * 2];
				WORD(primitive->r0) = WORD(face->colours[0]);
				WORD(primitive->r1) = WORD(face->colours[1]);
				WORD(primitive->r2) = WORD(face->colours[2]);
				for (number = 0; number < 3; number++)
					if (number != corner) {
						colour = &colours[number * 2];
						colour->r -= (colour->r - other->r) * part[number] / 4096;
						colour->g -= (colour->g - other->g) * part[number] / 4096;
						colour->b -= (colour->b - other->b) * part[number] / 4096;
					}
				gte_avsz3();
				gte_stotz(getScratchAddr(1));
				number = 376 - (primitive->y0 + primitive->y1 + primitive->y2);
				number = SCREEN_DEPTH + (ABS(number) >> 2);
				number += (face->farther_back & 0xF) * 32;
				addPrim(FrameOt + (number >> 1 & 2047), primitive);
				FADE_COLOURS(primitive, face, number);
			}
			PopMatrix();
		} else {
			whole_colours = (CVECTOR *)&whole.r0;
			WORD(whole.r0) = WORD(face->colours[0]);
			WORD(whole.r1) = WORD(face->colours[1]);
			WORD(whole.r2) = WORD(face->colours[2]);
			if (!(inside & 1)) {
				order[0] = 0;
				order[1] = 1;
				order[2] = 2;
			}
			if (!(inside & 2)) {
				order[0] = 1;
				order[1] = 0;
				order[2] = 2;
			}
			if (!(inside & 4)) {
				order[0] = 2;
				order[1] = 1;
				order[2] = 0;
			}
			x = corners[order[0]].vx;
			y = corners[order[0]].vy;
			z = corners[order[0]].vz;
			/* first the triangle with the cut on the side to order[1], then the one with that on the side to order[2] */
			for (number = 1; number < 3; number++) {
				primitive = (POLY_G3 *)NextPrimitive;
				setPolyG3((POLY_G3 *)NextPrimitive);
				NextPrimitive += sizeof(POLY_G3);
				WORD(primitive->r0) = WORD(whole_colours[0]);
				WORD(primitive->r1) = WORD(whole_colours[2]);
				WORD(primitive->r2) = WORD(whole_colours[4]);
				colours = (CVECTOR *)&primitive->r0;
				if (number == 2) {
					corners[order[1]].vx = corners[order[0]].vx;
					corners[order[1]].vy = corners[order[0]].vy;
					corners[order[1]].vz = corners[order[0]].vz;
					WORD(colours[order[1] * 2]) = WORD(first_colours[order[0] * 2]);
				}
				if (side == 1)
					part[0] = (y - model_part.high << 12) / (y - corners[order[number]].vy | 1);
				else
					part[0] = (model_part.low - y << 12) / (corners[order[number]].vy - y | 1);
				corners[order[0]].vx = x + (corners[order[number]].vx - x) * part[0] / 4096;
				corners[order[0]].vz = z + (corners[order[number]].vz - z) * part[0] / 4096;
				corners[order[0]].vy = (&model_part.low)[side];
				gte_ldv0(&corners[0]);
				gte_rtv0tr();
				gte_stsv(&turned[0]);
				gte_ldv0(&corners[1]);
				gte_rtv0tr();
				gte_stsv(&turned[1]);
				gte_ldv0(&corners[2]);
				gte_rtv0tr();
				gte_stsv(&turned[2]);
				PushMatrix();
				SetRotMatrix(&unit_matrix);
				SetTransMatrix(&unit_matrix);
				gte_ldv3c(turned);
				gte_rtpt();
				colour = &colours[order[0] * 2];
				other = &colours[order[number] * 2];
				colour->r -= (colour->r - other->r) * part[0] / 4096;
				colour->g -= (colour->g - other->g) * part[0] / 4096;
				colour->b -= (colour->b - other->b) * part[0] / 4096;
				if (number == 1) {
					gte_nclip();
					gte_stopz(getScratchAddr(2));
					if (TURN <= 0) {
						PopMatrix();
						break;
					}
					first_colours = colours;
				}
				gte_stsxy3_g3(primitive);
				gte_avsz3();
				gte_stotz(getScratchAddr(1));
				depth = 376 - (primitive->y0 + primitive->y1 + primitive->y2);
				primitive->code = face->colours[0].cd;
				depth = SCREEN_DEPTH + (ABS(depth) >> 2);
				depth += (face->farther_back & 0xF) * 32;
				addPrim(FrameOt + (depth >> 1 & 2047), primitive);
				FADE_COLOURS(primitive, face, depth);
				PopMatrix();
			}
		}
	}
}

/* Never written, like the two above. */
void blf_emit_unfinished_3(void) {}
void blf_emit_unfinished_4(void) {}
void blf_emit_unfinished_5(void) {}
void blf_emit_unfinished_6(void) {}
