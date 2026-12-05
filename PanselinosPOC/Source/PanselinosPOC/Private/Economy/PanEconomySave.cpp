// Pansélinos - Économie de l'ère 0 (lot E0-4)
// Sauvegarde et chargement de l'économie : format binaire petit-boutiste,
// écrit octet par octet (indépendant de la machine et du remplissage des
// structures), terminé par une somme de contrôle FNV-1a 64 bits.
//
// Disposition (format 1) :
//   « PANECO » 0x00 0x01, u32 format, u32 version des contrats,
//   u64 empreinte du catalogue, u64 empreinte de l'état,
//   i64 × 3 soldes, i64 reste de certification, u32 séquence de l'hôte,
//   u32 n + n × (u32 produit, i64 reste en milli-Crédits),
//   u32 n + n × u32 nœud acheté, u32 n + n × u32 objet scanné,
//   u32 n + n × enregistrement (registre),
//   u32 n + n × (u32 joueur, u32 séquence max, u32 m + m × enregistrement),
//   u64 somme de contrôle de tout ce qui précède.
// Enregistrement : u32 joueur, u32 séquence, u8 nature, u32 cible,
//   i64 quantité, i64 instant, u8 statut, u64 rang, i64 × 3 variation.
#include "Economy/PanEconomyAuthority.h"

namespace Pan::Economy
{
	namespace
	{
		const uint8_t kMagic[8] = { 'P', 'A', 'N', 'E', 'C', 'O', 0x00, 0x01 };

		class Writer
		{
		public:
			std::vector<uint8_t> Bytes;

			void U8(uint8_t V) { Bytes.push_back(V); }
			void U32(uint32_t V)
			{
				for (int I = 0; I < 4; ++I) Bytes.push_back(static_cast<uint8_t>((V >> (8 * I)) & 0xFFu));
			}
			void U64(uint64_t V)
			{
				for (int I = 0; I < 8; ++I) Bytes.push_back(static_cast<uint8_t>((V >> (8 * I)) & 0xFFu));
			}
			void I64(int64_t V) { U64(static_cast<uint64_t>(V)); }
			void Count(size_t N) { U32(static_cast<uint32_t>(N)); }

			void Record(const TxRecord& R)
			{
				U32(R.Request.Id.Player);
				U32(R.Request.Id.Seq);
				U8(static_cast<uint8_t>(R.Request.Kind));
				U32(R.Request.Target);
				I64(R.Request.Quantity);
				I64(R.Request.TimeMs);
				U8(static_cast<uint8_t>(R.Status));
				U64(R.LedgerIndex);
				for (Amount A : R.Delta.Values) I64(A);
			}
		};

		class Reader
		{
		public:
			Reader(const std::vector<uint8_t>& InBytes, size_t InEnd) : Bytes(InBytes), End(InEnd) {}

			bool bOk = true;

			uint8_t U8()
			{
				if (!Need(1)) return 0;
				return Bytes[Pos++];
			}
			uint32_t U32()
			{
				if (!Need(4)) return 0;
				uint32_t V = 0;
				for (int I = 0; I < 4; ++I) V |= uint32_t(Bytes[Pos++]) << (8 * I);
				return V;
			}
			uint64_t U64()
			{
				if (!Need(8)) return 0;
				uint64_t V = 0;
				for (int I = 0; I < 8; ++I) V |= uint64_t(Bytes[Pos++]) << (8 * I);
				return V;
			}
			int64_t I64() { return static_cast<int64_t>(U64()); }

			/** Nombre d'éléments, borné par ce qui reste à lire (fichier tronqué ou forgé). */
			uint32_t Count(size_t MinBytesEach)
			{
				const uint32_t N = U32();
				if (!bOk) return 0;
				if (MinBytesEach > 0 && uint64_t(N) * MinBytesEach > uint64_t(End - Pos)) { bOk = false; return 0; }
				return N;
			}

			TxRecord Record()
			{
				TxRecord R;
				R.Request.Id.Player = U32();
				R.Request.Id.Seq = U32();
				R.Request.Kind = static_cast<TxKind>(U8());
				R.Request.Target = U32();
				R.Request.Quantity = I64();
				R.Request.TimeMs = I64();
				R.Status = static_cast<TxStatus>(U8());
				R.LedgerIndex = U64();
				for (Amount& A : R.Delta.Values) A = I64();
				return R;
			}

			bool AtEnd() const { return Pos == End; }

		private:
			const std::vector<uint8_t>& Bytes;
			size_t End;
			size_t Pos = 0;

			bool Need(size_t N)
			{
				if (!bOk || End - Pos < N) { bOk = false; return false; }
				return true;
			}
		};

		constexpr size_t kRecordBytes = 4 + 4 + 1 + 4 + 8 + 8 + 1 + 8 + 8 * kNumCurrencies;
	}

	std::vector<uint8_t> EconomyAuthority::Save() const
	{
		Writer W;
		for (uint8_t B : kMagic) W.U8(B);
		W.U32(kSaveFormatVersion);
		W.U32(kVersion);
		W.U64(Catalog.Fingerprint);
		W.U64(StateHash());
		for (Amount A : Balances.Values) W.I64(A);
		W.I64(CertificationCarryCm2);
		W.U32(HostSeq);
		W.Count(SaleCarryMilliCredits.size());
		for (const auto& C : SaleCarryMilliCredits)
		{
			W.U32(C.first);
			W.I64(C.second);
		}
		W.Count(Owned.size());
		for (MatrixNodeId N : Owned) W.U32(N);
		W.Count(Scanned.size());
		for (HeritageObjectId O : Scanned) W.U32(O);
		W.Count(Ledger.size());
		for (const TxRecord& R : Ledger) W.Record(R);
		W.Count(Channels.size());
		for (const auto& Ch : Channels)
		{
			W.U32(Ch.first);
			W.U32(Ch.second.MaxSeq);
			W.Count(Ch.second.Recent.size());
			for (const auto& R : Ch.second.Recent) W.Record(R.second);
		}
		W.U64(HashBytes(W.Bytes.data(), W.Bytes.size()));
		return W.Bytes;
	}

	LoadReport EconomyAuthority::Load(const std::vector<uint8_t>& Bytes)
	{
		LoadReport Report;
		if (Bytes.size() < sizeof(kMagic) + 8)
		{
			Report.Error = "sauvegarde trop courte";
			return Report;
		}
		const size_t Body = Bytes.size() - 8;
		uint64_t Stored = 0;
		for (int I = 0; I < 8; ++I) Stored |= uint64_t(Bytes[Body + size_t(I)]) << (8 * I);
		if (HashBytes(Bytes.data(), Body) != Stored)
		{
			Report.Error = "somme de contrôle fausse (fichier abîmé)";
			return Report;
		}

		Reader R(Bytes, Body);
		for (uint8_t B : kMagic)
		{
			if (R.U8() != B) { Report.Error = "ce n'est pas une sauvegarde de l'économie"; return Report; }
		}
		const uint32_t Format = R.U32();
		const uint32_t Contracts = R.U32();
		if (Format != kSaveFormatVersion) { Report.Error = "format de sauvegarde " + std::to_string(Format) + " inconnu"; return Report; }
		if (Contracts != kVersion) { Report.Error = "sauvegarde écrite avec les contrats v" + std::to_string(Contracts); return Report; }
		const uint64_t SavedFingerprint = R.U64();
		Report.SavedStateHash = R.U64();

		// État temporaire : celui de cet objet n'est remplacé qu'en cas de succès.
		EconomyAuthority Temp(Catalog, Options);
		Temp.EventSink = EventSink;
		Temp.bHasHeritageList = bHasHeritageList;
		Temp.HeritageObjects = HeritageObjects;

		for (Amount& A : Temp.Balances.Values) A = R.I64();
		Temp.CertificationCarryCm2 = R.I64();
		Temp.HostSeq = R.U32();
		uint32_t N = R.Count(12);
		for (uint32_t I = 0; I < N; ++I)
		{
			const uint32_t Product = R.U32();
			Temp.SaleCarryMilliCredits[Product] = R.I64();
		}
		N = R.Count(4);
		for (uint32_t I = 0; I < N; ++I) Temp.Owned.insert(R.U32());
		N = R.Count(4);
		for (uint32_t I = 0; I < N; ++I) Temp.Scanned.insert(R.U32());
		N = R.Count(kRecordBytes);
		Temp.Ledger.reserve(N);
		for (uint32_t I = 0; I < N; ++I) Temp.Ledger.push_back(R.Record());
		N = R.Count(12);
		for (uint32_t I = 0; I < N; ++I)
		{
			const PlayerId Player = R.U32();
			PlayerChannel& Ch = Temp.Channels[Player];
			Ch.MaxSeq = R.U32();
			const uint32_t M = R.Count(kRecordBytes);
			for (uint32_t J = 0; J < M; ++J)
			{
				const TxRecord Rec = R.Record();
				Ch.Recent[Rec.Request.Id.Seq] = Rec;
			}
		}
		if (!R.bOk || !R.AtEnd())
		{
			Report.Error = "sauvegarde tronquée ou mal formée";
			return Report;
		}

		// Cohérence : soldes et reports positifs, registre numéroté de 1 à n,
		// nœuds achetés connus du catalogue courant.
		for (Amount A : Temp.Balances.Values)
		{
			if (A < 0) { Report.Error = "solde négatif dans la sauvegarde"; return Report; }
		}
		if (Temp.CertificationCarryCm2 < 0) { Report.Error = "reste de certification négatif"; return Report; }
		for (const auto& C : Temp.SaleCarryMilliCredits)
		{
			if (C.second < 0 || C.second >= 1000) { Report.Error = "reste de vente invalide"; return Report; }
		}
		Temp.LedgerDigest = kFnvOffset;
		for (size_t I = 0; I < Temp.Ledger.size(); ++I)
		{
			const TxRecord& Rec = Temp.Ledger[I];
			if (Rec.LedgerIndex != uint64_t(I) + 1 || !Rec.IsAccepted())
			{
				Report.Error = "registre mal numéroté au rang " + std::to_string(I + 1);
				return Report;
			}
			Temp.LedgerDigest = HashTxRecord(Temp.LedgerDigest, Rec);
		}
		for (MatrixNodeId Node : Temp.Owned)
		{
			if (!Catalog.FindNode(Node))
			{
				Report.Error = "nœud acheté " + std::to_string(Node) + " absent du catalogue courant";
				return Report;
			}
		}
		Temp.RecomputeDerived();

		Report.bCatalogChanged = SavedFingerprint != Catalog.Fingerprint;
		if (!Report.bCatalogChanged && Temp.StateHash() != Report.SavedStateHash)
		{
			Report.Error = "empreinte de l'état différente de celle de la sauvegarde";
			return Report;
		}

		*this = Temp;
		Report.bOk = true;
		return Report;
	}
}
