// Pansélinos - Sol proche : écrit les maillages de cailloux et de blocs en OBJ,
// pour import dans Unreal (import_rocks.py). Les OBJ ne sont pas versionnés :
// ils se régénèrent à l'identique.
//   export_rocks <dossier> [sous-divisions des blocs, défaut 4]
#include "GroundDetail/PanRockMesh.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

using namespace Pan::GroundDetail;

int main(int Argc, char** Argv)
{
	if (Argc < 2)
	{
		std::printf("usage : export_rocks <dossier> [sous-divisions des blocs]\n");
		return 2;
	}
	const std::string Dir = Argv[1];
	const int RockSub = Argc > 2 ? std::atoi(Argv[2]) : 4;
	for (int Style = 0; Style < 2; ++Style)
		for (int V = 0; V < 12; ++V)
		{
			const RockMesh M = BuildRockMesh(RockStyle(Style), V, Style == 0 ? 2 : RockSub);
			char Name[64];
			std::snprintf(Name, sizeof(Name), "/SM_%s_%02d.obj", Style == 0 ? "Caillou" : "Bloc", V);
			const std::string Path = Dir + Name;
			FILE* F = std::fopen(Path.c_str(), "w");
			if (!F) { std::printf("impossible d'écrire %s\n", Path.c_str()); return 1; }
			// OBJ en mètres, z vers le haut ; import_rocks.py convertit en cm et en repère Unreal.
			std::fprintf(F, "# Pansélinos %s %d, empreinte %016llx\n", Style == 0 ? "caillou" : "bloc", V, static_cast<unsigned long long>(M.Hash));
			const size_t NV = M.Positions.size() / 3;
			for (size_t I = 0; I < NV; ++I)
				std::fprintf(F, "v %.6f %.6f %.6f\n", double(M.Positions[3 * I]), double(M.Positions[3 * I + 1]), double(M.Positions[3 * I + 2]));
			for (size_t I = 0; I < NV; ++I)
				std::fprintf(F, "vn %.6f %.6f %.6f\n", double(M.Normals[3 * I]), double(M.Normals[3 * I + 1]), double(M.Normals[3 * I + 2]));
			// UV : projection selon l'axe dominant de la normale (cube), 1 UV = 1 diamètre. Le matériau
			// des cailloux travaille en coordonnées du monde ; ces UV évitent l'ensure d'Interchange
			// sur un maillage sans UV et servent aux lightmaps si besoin.
			for (size_t I = 0; I < NV; ++I)
			{
				const double PX = double(M.Positions[3 * I]), PY = double(M.Positions[3 * I + 1]), PZ = double(M.Positions[3 * I + 2]);
				const double AX = std::fabs(double(M.Normals[3 * I])), AY = std::fabs(double(M.Normals[3 * I + 1])), AZ = std::fabs(double(M.Normals[3 * I + 2]));
				double U, Vv;
				if (AZ >= AX && AZ >= AY) { U = PX; Vv = PY; }
				else if (AX >= AY) { U = PY; Vv = PZ; }
				else { U = PX; Vv = PZ; }
				std::fprintf(F, "vt %.6f %.6f\n", U + 0.5, Vv + 0.5);
			}
			for (size_t T = 0; T + 2 < M.Indices.size(); T += 3)
			{
				const unsigned A = M.Indices[T] + 1u, B = M.Indices[T + 1] + 1u, C = M.Indices[T + 2] + 1u;
				std::fprintf(F, "f %u/%u/%u %u/%u/%u %u/%u/%u\n", A, A, A, B, B, B, C, C, C);
			}
			std::fclose(F);
			std::printf("%s : %zu sommets, %zu triangles, hauteur %.2f\n", Path.c_str(), NV, M.Indices.size() / 3, double(M.HeightM));
		}
	return 0;
}
