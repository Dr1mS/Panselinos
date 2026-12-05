// Pansélinos - lot E0-8 : données patrimoniales de la Base Tranquillité.
// FICHIER GÉNÉRÉ par tools/heritage/make_heritage_data.py depuis
// PanselinosPOC/Data/Heritage/apollo11.json : ne pas modifier à la main.
// Inclus seulement par Private/Heritage/PanHeritageCatalog.cpp.

namespace Pan::Heritage::Data
{
	inline constexpr SourceRecord kSources[] = {
		{ "lroc2016", "Wagner R.V., Nelson D.M., Plescia J.B., Robinson M.S., Speyerer E.J., Mazarico E. (2017), Coordinates of anthropogenic features on the Moon, Icarus 283, 92-103, doi:10.1016/j.icarus.2016.05.011 ; table « 2016 LROC Coordinates of Human Features » (LROC, ASU) : Apollo 11 LM 0,67416 N 23,47314 E, -1926 m, ±0,3 m ; Apollo 11 PSE 0,67322 N 23,47315 E, -1928 m, ±0,4 m (repère Mean Earth, élévations GLD100).", "https://lroc.im-ldi.com/data/support/downloads/2016_LROC_Coordinates_of_Human_Features.pdf" },
		{ "davies1987", "Davies M.E. et al. (1987), J. Geophys. Res. 92, 14177-14184, repris par l'Apollo Lunar Surface Journal (« Landing Site Coordinates ») et le NSSDC : Apollo 11 LM 0,67409 N 23,47298 E ; LRRR 0,67337 N 23,47293 E (repère IAU Mean Earth / Polar Axis). Seul l'écart LRRR - LM est utilisé ici, appliqué à la position LROC du LM.", "https://apollojournals.org/alsj/alsjcoords.html" },
		{ "ilrs", "International Laser Ranging Service, fiche Apollo 11 : réflecteur à 0,6734 N 23,473 E ; Wikipédia (List of retroreflectors on the Moon) : 0,6734 N 23,4731 E. Sert de contrôle (arrondis à 1e-4 degré, soit ±1,5 m).", "https://ilrs.gsfc.nasa.gov/missions/satellite_missions/current_missions/ap11_general.html" },
		{ "alsj_clsout", "Jones E.M., Apollo 11 Lunar Surface Journal, « EASEP Deployment and Closeout » : « the LRRR is 60 feet (18 meters) from the center of the minus-Y (southern) foot pad » ; la caméra stéréo de proximité (ALSCC) « left upright on a boulder about 2 [à 3] meters northeast of the LRRR » ; le paquet commémoratif lancé depuis le LM « falls to Neil's right », au pied de l'échelle.", "https://apollojournals.org/alsj/a11/a11.clsout.html" },
		{ "alsj_photogrammetry", "Pustynski V.-V. et Jones E.M., « Apollo 11 Photogrammetry » et « Pan Camera Station Locations » (ALSJ, révision 2012-2013) : repère d'origine le patin nord, X vers le patin ouest (+Z), Y vers le patin sud ; Pan 1 (pied de l'échelle) 5,71 / 3,95 m ; Pan 5 (bord de Little West) moyenne -51,9 / 25,8 m (écart-type 0,47 / 0,60 m) ; le bloc f est « 31 m from the center of the LM and only 10 m west of the TV camera ».", "https://apollojournals.org/alsj/a11/a11Photogrammetry.html" },
		{ "sp214", "NASA SP-214, Apollo 11 Preliminary Science Report (1969) : cratère de 33 m de diamètre (Little West) à environ 60 m à l'est du LM, point le plus lointain atteint (Armstrong) ; « The television camera can be seen beyond and to the right of the SWC » (fig. 1-29) ; drapeau et expériences « immediately outside the window » vus de la cabine.", "https://www.lpi.usra.edu/lunar/documents/NASA-SP-214.pdf" },
		{ "usgs_transcript", "Schleicher D. (éd.), Geologic Transcript from Apollo 11 Mission, USGS Interagency Report Astrogeology 20 (1969) : position du sismomètre « about in the nine or nine-thirty position » (horloge du LM, 12 h = +Z vers l'ouest, 9 h = sud) ; panorama « at the LM seven-thirty position at about 60 feet » (Pan 4, sud-est, cohérent avec le repère des patins).", "https://pubs.usgs.gov/of/1970/0287/report.pdf" },
		{ "nasa2011", "NASA (2011, rév. A), NASA's Recommendations to Space-Faring Entities: How to Protect and Preserve the Historic and Scientific Value of U.S. Government Lunar Artifacts, §A3-2 et figure 4 : « Apollo 11 AB [Artifact Boundary] extends 75 m from the LM descent stage ».", "https://www.nasa.gov/pdf/617743main_NASA-USG_LUNAR_HISTORIC_SITES_RevA-508.pdf" },
		{ "lroc_m175124932", "LROC, « A Stark Beauty All Its Own » (M. Robinson, 7 mars 2012), image NAC M175124932R prise à 24 km : traces autour du LM, du LRRR et du PSEP, couvercle largué du LRRR visible, une trace mène à Little West « around 50 meters to the east of the LM ».", "https://lroc.im-ldi.com/posts/484" },
		{ "gdd", "GDD Pansélinos v0.10, §2.3 (objets à placer : étage de descente, drapeau couché, sismomètre, rétroréflecteur, disque, sacs, traces ; drapeau renversé au décollage ; sac à vomi, deux collecteurs d'urine et un « defecation collection device » d'après le Catalogue of Manmade Material on the Moon de la NASA) et §6 (aucun gag dans un rayon de 50 m).", "Pansélinos _ Game Design Document v0.9.md" },
		{ "lm_specs", "Dimensions du LM : train d'atterrissage déployé de 9,4 m (31 ft) de diagonale entre patins, étage de descente d'environ 4,2 m de côté et 3,2 m de haut ; drapeau de 3 × 5 pieds (0,9 × 1,5 m) ; LRRR de 46 × 46 cm (NASA, Apollo News Reference et SP-214).", "https://www.lpi.usra.edu/lunar/documents/NASA-SP-214.pdf" },
	};

	inline constexpr SiteRecord kSites[] = {
		{ "base_tranquillite", "patrimoine.base_tranquillite.nom", "codex.base_tranquillite", "etage_descente", 125.0, 150.0, 176714587LL },
	};

	inline constexpr ZoneRecord kZones[] = {
		{ "zone_apollo11_artefacts", "base_tranquillite", "nasa2011", 75.0 },
	};

	inline constexpr PrimitiveRecord kPrimitives[] = {
		{ PlaceholderShape::Box, { 4.2, 4.2, 1.7 }, { 0.0, 0.0, 1.5 }, 45.0, false }, // etage_descente
		{ PlaceholderShape::Cylinder, { 0.9, 0.9, 0.1 }, { -4.7, 0.0, 0.0 }, 0.0, false }, // etage_descente
		{ PlaceholderShape::Cylinder, { 0.9, 0.9, 0.1 }, { 4.7, 0.0, 0.0 }, 0.0, false }, // etage_descente
		{ PlaceholderShape::Cylinder, { 0.9, 0.9, 0.1 }, { 0.0, 4.7, 0.0 }, 0.0, false }, // etage_descente
		{ PlaceholderShape::Cylinder, { 0.9, 0.9, 0.1 }, { 0.0, -4.7, 0.0 }, 0.0, false }, // etage_descente
		{ PlaceholderShape::Box, { 0.6, 0.6, 0.6 }, { 0.0, 0.0, 0.3 }, 0.0, false }, // sismometre
		{ PlaceholderShape::Box, { 0.9, 0.6, 0.02 }, { -0.8, 0.0, 0.4 }, 0.0, false }, // sismometre
		{ PlaceholderShape::Box, { 0.9, 0.6, 0.02 }, { 0.8, 0.0, 0.4 }, 0.0, false }, // sismometre
		{ PlaceholderShape::Box, { 0.46, 0.46, 0.3 }, { 0.0, 0.0, 0.25 }, 0.0, false }, // retroreflecteur
		{ PlaceholderShape::Box, { 0.3, 0.3, 0.45 }, { 0.0, 0.0, 0.45 }, 0.0, false }, // camera_stereo_alscc
		{ PlaceholderShape::Sphere, { 0.5, 0.5, 0.3 }, { 0.0, 0.0, 0.1 }, 0.0, false }, // camera_stereo_alscc
		{ PlaceholderShape::Box, { 1.5, 0.9, 0.02 }, { 0.0, 0.0, 0.02 }, -35.0, false }, // drapeau
		{ PlaceholderShape::Cylinder, { 0.03, 0.03, 2.4 }, { 0.0, 0.0, 0.03 }, -35.0, true }, // drapeau
		{ PlaceholderShape::Cylinder, { 0.08, 0.08, 1.3 }, { 0.0, 0.0, 0.65 }, 0.0, false }, // camera_tv
		{ PlaceholderShape::Box, { 0.27, 0.43, 0.17 }, { 0.0, 0.0, 1.4 }, 0.0, false }, // camera_tv
		{ PlaceholderShape::Box, { 0.2, 0.12, 0.03 }, { 0.0, 0.0, 0.02 }, 20.0, false }, // disque_commemoratif
		{ PlaceholderShape::Sphere, { 0.5, 0.4, 0.3 }, { 0.0, 0.0, 0.15 }, 0.0, false }, // sacs_largues
		{ PlaceholderShape::Sphere, { 0.4, 0.4, 0.25 }, { 0.9, 0.5, 0.12 }, 0.0, false }, // sacs_largues
		{ PlaceholderShape::Box, { 0.6, 0.3, 0.8 }, { -0.8, -0.6, 0.15 }, 60.0, true }, // sacs_largues
		{ PlaceholderShape::Box, { 0.6, 0.3, 0.8 }, { -0.2, 1.1, 0.15 }, -15.0, true }, // sacs_largues
	};

	inline constexpr ObjectRecord kObjects[] = {
		{ "etage_descente", "base_tranquillite", PositionForm::LatLon, 0.67416, 23.47314, -1926.0, nullptr, 0.0, 0.0, 0.3, false, 5.2, true, "nasa3d_apollo_lunar_module", "lroc2016,lm_specs", 0, 5 },
		{ "sismometre", "base_tranquillite", PositionForm::LatLon, 0.67322, 23.47315, -1928.0, nullptr, 0.0, 0.0, 0.4, false, 1.5, true, nullptr, "lroc2016,usgs_transcript", 5, 3 },
		{ "retroreflecteur", "base_tranquillite", PositionForm::Offset, 0.0, 0.0, 0.0, "etage_descente", -1.51, -21.81, 2.0, false, 0.8, true, nullptr, "davies1987,ilrs,alsj_clsout", 8, 1 },
		{ "camera_stereo_alscc", "base_tranquillite", PositionForm::Offset, 0.0, 0.0, 0.0, "retroreflecteur", 1.8, 1.8, 2.0, true, 0.5, true, nullptr, "alsj_clsout", 9, 2 },
		{ "drapeau", "base_tranquillite", PositionForm::Offset, 0.0, 0.0, 0.0, "etage_descente", -7.0, 5.0, 5.0, true, 1.6, true, nullptr, "gdd,sp214,alsj_photogrammetry,lm_specs", 11, 2 },
		{ "camera_tv", "base_tranquillite", PositionForm::Offset, 0.0, 0.0, 0.0, "etage_descente", -13.0, 17.0, 6.0, true, 0.9, true, nullptr, "alsj_photogrammetry,sp214", 13, 2 },
		{ "disque_commemoratif", "base_tranquillite", PositionForm::Offset, 0.0, 0.0, 0.0, "etage_descente", -6.2, -0.0, 2.0, true, 0.4, true, nullptr, "gdd,alsj_clsout,alsj_photogrammetry", 15, 1 },
		{ "sacs_largues", "base_tranquillite", PositionForm::Offset, 0.0, 0.0, 0.0, "etage_descente", -8.5, 1.7000000000000002, 4.0, true, 2.0, true, nullptr, "gdd", 16, 4 },
		{ "traces_little_west", "base_tranquillite", PositionForm::Offset, 0.0, 0.0, 0.0, "etage_descente", 51.9, -21.1, 7.0, true, 3.0, true, nullptr, "alsj_photogrammetry,sp214,lroc_m175124932", 20, 0 },
	};
}
