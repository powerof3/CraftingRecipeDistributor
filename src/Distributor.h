#pragma once

#include "Common.h"
#include "Smelt.h"
#include "Temper.h"

namespace CRAFT
{
	struct LookupResult
	{
		bool HasOldConfigs();
		void ShowOldFolderWarning() const;

		std::vector<std::string> oldConfigs;
	};
	
	class Manager : public REX::TSingleton<Manager>
	{
	public:
		void LoadSettings();
		void LoadOverwrites();
		void Distribute();

		RE::BGSConstructibleObject* FindConstructible(RE::BGSKeyword* a_bench, RE::TESForm* a_createdItem) const;

		void AddGeneratedConstructible(RE::BGSConstructibleObject* a_obj);

		void ShowOldFolderWarning() const;

	private:
		static constexpr auto configPath = R"(Data\SKSE\Plugins\po3_CraftingRecipeDistributor.ini)"sv;

		void InitData();

		void CreateStandardRecipes(TYPE a_type, RE::TESBoundObject* a_form);
		void CreateJewelryRecipes(RE::TESObjectARMO* a_armor);
		void CreateClutterRecipes(RE::TESObjectMISC* a_miscObj);

		void Clear();

		// members
		RE::TESObjectMISC*                                          ironIngot{};
		RE::TESObjectMISC*                                          dwemerIngot{};
		RE::TESObjectMISC*                                          goldIngot{};
		RE::TESObjectMISC*                                          silverIngot{};
		TEMPER                                                      temper;
		SMELT                                                       smelt;
		std::vector<RE::BGSConstructibleObject*>                    vanillaConstructibles{};
		std::vector<RE::BGSConstructibleObject*>                    generatedConstructibles{};
		Map<RE::TESForm*, std::vector<RE::BGSConstructibleObject*>> constructiblesMap{};
		LookupResult                                                lookupResult{};

		static constexpr std::array<std::string_view, 7> ironMats = { "iron", "pick", "kettle", "lantern", "knife", "scissor", "scalpel" };
	};
}
