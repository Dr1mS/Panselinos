// Pansélinos - GroundPatch
// Modèle flottant strict pour les fichiers du patch de sol.
//
// Unreal compile par défaut avec /fp:fast sous MSVC : le compilateur peut alors
// réassocier les additions ou fusionner a*b+c en FMA, et le résultat change
// d'une option de build ou d'un processeur à l'autre. Chaque .cpp du patch
// s'entoure de PAN_FP_STRICT_BEGIN / PAN_FP_STRICT_END pour forcer, sur sa
// portée, une sémantique IEEE-754 précise sans contraction FMA.
//
// GCC n'a pas d'équivalent fiable par pragma : le banc (CMake) passe
// -ffp-contract=off -fno-fast-math.
#pragma once

#if defined(_MSC_VER) && !defined(__clang__)
	#define PAN_FP_STRICT_BEGIN __pragma(float_control(precise, on, push)) __pragma(fp_contract(off))
	#define PAN_FP_STRICT_END __pragma(float_control(pop))
#elif defined(__clang__)
	#define PAN_FP_STRICT_BEGIN _Pragma("float_control(precise, on, push)") _Pragma("clang fp contract(off)")
	#define PAN_FP_STRICT_END _Pragma("float_control(pop)")
#else
	#define PAN_FP_STRICT_BEGIN
	#define PAN_FP_STRICT_END
#endif
