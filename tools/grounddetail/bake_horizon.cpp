// Pansélinos - Sol proche : carte d'horizon d'une texture de hauteur.
// Entrée et sortie en fichiers bruts (le script bake_horizon.py lit et écrit
// les PNG) : hauteurs float32 petit-boutiste, ligne par ligne.
//   bake_horizon <hauteurs.f32> <largeur> <hauteur> <pixel_m> <portee_px> <sortie0.rgba> <sortie1.rgba>
#include "GroundDetail/PanMicroShadow.h"

#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace Pan::GroundDetail;

int main(int Argc, char** Argv)
{
	if (Argc != 8)
	{
		std::printf("usage : bake_horizon <hauteurs.f32> <largeur> <hauteur> <pixel_m> <portee_px> <sortie0.rgba> <sortie1.rgba>\n");
		return 2;
	}
	const int W = std::atoi(Argv[2]), H = std::atoi(Argv[3]);
	HorizonBakeParams P;
	P.PixelM = std::atof(Argv[4]);
	P.MaxDistancePx = std::atoi(Argv[5]);
	if (W < 2 || H < 2) return 2;
	std::vector<float> Heights(size_t(W) * size_t(H));
	FILE* F = std::fopen(Argv[1], "rb");
	if (!F || std::fread(Heights.data(), sizeof(float), Heights.size(), F) != Heights.size())
	{
		std::printf("lecture impossible : %s\n", Argv[1]);
		if (F) std::fclose(F);
		return 1;
	}
	std::fclose(F);
	HorizonMap M;
	if (!BakeHorizon(Heights.data(), W, H, P, M)) { std::printf("paramètres invalides\n"); return 1; }
	const std::vector<uint8_t>* Out[2] = { &M.Rgba0, &M.Rgba1 };
	for (int K = 0; K < 2; ++K)
	{
		FILE* O = std::fopen(Argv[6 + K], "wb");
		if (!O || std::fwrite(Out[K]->data(), 1, Out[K]->size(), O) != Out[K]->size())
		{
			std::printf("écriture impossible : %s\n", Argv[6 + K]);
			if (O) std::fclose(O);
			return 1;
		}
		std::fclose(O);
	}
	std::printf("EMPREINTE horizon_texture=%016" PRIx64 "\n", M.Hash);
	return 0;
}
