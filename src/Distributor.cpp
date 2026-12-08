#include "Distributor.h"

namespace CRAFT
{
	void Manager::LoadOverwrites()
	{
		REX::INFO("{:*^30}", "OVERWRITES");

		std::vector<std::string> configs = clib_util::distribution::get_configs(R"(Data\CraftingRecipeDistributor)", "_CRD"sv);

		if (configs.empty()) {
			if (lookupResult.HasOldConfigs()) {
				return;
			}
			REX::WARN("No .ini files with _CRD suffix were found in Data\\CraftingRecipeDistributor folder, aborting...");
			return;
		}

		REX::INFO("{} matching inis found...", configs.size());

		for (auto& path : configs) {
			REX::INFO("\tINI : {}", path);

			CSimpleIniA ini;
			ini.SetUnicode();
			ini.SetMultiKey();
			ini.SetAllowKeyOnly();

			if (const auto rc = ini.LoadFile(path.c_str()); rc < 0) {
				REX::ERROR("\t\tcouldn't read INI");
				continue;
			}

			smelt.LoadINIData(ini, "SMELT");
			smelt.LoadBlackList(ini, "SMELT_BlackList");

			temper.LoadINIData(ini, "TEMPER");
			temper.LoadBlackList(ini, "TEMPER_BlackList");
		}
	}

	bool LookupResult::HasOldConfigs()
	{
		oldConfigs = distribution::get_configs(R"(Data\)", "_CRD");

		if (oldConfigs.empty()) {
			return false;
		}

		REX::WARN("Crafting Recipe Distributor: {} _CRD INI(s) in Data not loaded. Move them to Data\\CraftingRecipeDistributor", oldConfigs.size());
		for (const auto& config : oldConfigs) {
			REX::WARN("\t{}", config);
		}

		return true;
	}

	void LookupResult::ShowOldFolderWarning() const
	{
		if (!oldConfigs.empty()) {
			SKSE::GetTaskInterface()->AddTask([this]() {
				class ResultCallback : public RE::IMessageBoxCallback
				{
				public:
					void operator()(std::uint8_t a_button) override
					{
						if (a_button == 1) {
							REX::W32::TerminateProcess(REX::W32::GetCurrentProcess(), EXIT_FAILURE);  // Main->quitGame has a weird delay
						}
					}
				};

				const auto count = oldConfigs.size();
				auto       message = std::format(
					"Crafting Recipe Distributor\n\n"
					"Found {} _CRD.ini config(s) in the Data folder. Crafting Recipe Distributor {} only loads configs from Data\\CraftingRecipeDistributor.\n\n"
					"Move them to Data\\CraftingRecipeDistributor, or install powerofthree's Config Updater (MO2 plugin or Vortex extension) to move them automatically.",
					count, Version::NAME);

				RE::BSString               gameMessage{ message };
				RE::BSTArray<RE::BSString> buttons{ *"sOk"_gs, *"sExitGameAffirm"_gs };

				const RE::BSTSmartPointer<RE::IMessageBoxCallback> callback{ RE::make_smart<ResultCallback>() };
				RE::MessageBoxMenu::Create(gameMessage, callback, 0, RE::WARNING_TYPES::kInGameMessage, RE::UI_DEPTH_PRIORITY::kMessage, buttons);
			});
		}
	}

	void Manager::LoadSettings()
	{
		REX::INFO("{:*^30}", "SETTINGS");

		const auto store = REX::FIniSettingStore::GetSingleton();
		store->Init(configPath.data(), "");

		store->Load();
		store->Save();

		REX::INFO("SMELT");
		REX::INFO("\tmax weapon cap : {}", smelt.maxWeapAmount.GetValue());
		REX::INFO("\tmax armor cap : {}", smelt.maxArmorAmount.GetValue());
		REX::INFO("\tmax jewelry cap : {}", smelt.maxJewelryAmount.GetValue());
		REX::INFO("\tmax clutter cap : {}", smelt.maxClutterAmount.GetValue());
		REX::INFO("\tauto cap : {}", smelt.autoCap.GetValue());
	}

	void Manager::AddGeneratedConstructible(RE::BGSConstructibleObject* a_obj)
	{
		generatedConstructibles.push_back(a_obj);
	}

	void Manager::ShowOldFolderWarning() const
	{
		lookupResult.ShowOldFolderWarning();
	}

	void Manager::InitData()
	{
		ironIngot = RE::TESForm::LookupByID<RE::TESObjectMISC>(0x5ACE4);
		dwemerIngot = RE::TESForm::LookupByID<RE::TESObjectMISC>(0xDB8A2);
		goldIngot = RE::TESForm::LookupByID<RE::TESObjectMISC>(0x5AD9E);
		silverIngot = RE::TESForm::LookupByID<RE::TESObjectMISC>(0x5ACE3);

		smelt.InitData();
		temper.InitData();

		RE::ClearFileCache();

		const auto& cobjArray = RE::TESDataHandler::GetSingleton()->GetFormArray<RE::BGSConstructibleObject>();
		vanillaConstructibles.reserve(cobjArray.size());
		for (const auto& cobj : cobjArray) {
			vanillaConstructibles.emplace_back(cobj);
		}

		constructiblesMap.reserve(vanillaConstructibles.size());
		for (const auto& cobj : vanillaConstructibles) {
			if (cobj && cobj->createdItem) {
				constructiblesMap[cobj->createdItem].push_back(cobj);
			}
		}
	}

	void Manager::CreateStandardRecipes(TYPE a_type, RE::TESBoundObject* a_form)
	{
		if (!smelt.CreateRecipe(a_type, a_form)) {
			if (auto formCount = smelt.keywordMap.GetData(a_form)) {
				smelt.CreateRecipe(a_type, a_form, formCount->form, formCount->count);
			}
		}
		if (!temper.CreateRecipe(a_form)) {
			if (auto formCount = temper.keywordMap.GetData(a_form)) {
				temper.CreateRecipe(a_form, formCount->form, formCount->count);
			}
		}
	}

	void Manager::CreateJewelryRecipes(RE::TESObjectARMO* a_armor)
	{
		if (smelt.CreateRecipe(TYPE::kJewel, a_armor)) {
			return;
		}

		RE::TESBoundObject* ingot = nullptr;
		std::uint16_t       numConstructed = 0;

		if (auto formCount = smelt.keywordMap.GetData(a_armor)) {
			ingot = static_cast<RE::TESBoundObject*>(formCount->form);
			numConstructed = formCount->count;
		} else {
			const auto src = a_armor->templateArmor ? a_armor->templateArmor : a_armor;

			auto path = src->worldModels[0].GetModel();
			if (REX::STR::IS_EMPTY(path)) {
				path = src->worldModels[1].GetModel();
			}
			const auto model = REX::STR::TO_LOWER(path);
			const auto edid = REX::STR::TO_LOWER(editorID::get_editorID(src));

			if (model.contains("gold") || edid.contains("gold")) {
				ingot = goldIngot;
			} else if (model.contains("silver") || edid.contains("silver")) {
				ingot = silverIngot;
			}
		}

		if (ingot) {
			std::int32_t numRequired = 1;

			auto itemWeight = a_armor->GetWeight();
			auto ingotWeight = ingot->GetWeight();
			if (itemWeight == 0.0f) {
				itemWeight = 0.1f;
			}
			if (ingotWeight == 0.0f) {
				ingotWeight = 0.1f;
			}
			if (itemWeight < ingotWeight) {
				numRequired = static_cast<std::int32_t>(ingotWeight / itemWeight);
			}

			smelt.CreateRecipe(TYPE::kJewel, a_armor, ingot, numConstructed, numRequired);
		}
	}

	void Manager::CreateClutterRecipes(RE::TESObjectMISC* a_miscObj)
	{
		if (smelt.CreateRecipe(TYPE::kClutter, a_miscObj)) {
			return;
		}

		RE::TESBoundObject* ingot = nullptr;
		std::uint16_t       numConstructed = 0;

		if (auto formCount = smelt.keywordMap.GetData(a_miscObj)) {
			ingot = static_cast<RE::TESBoundObject*>(formCount->form);
			numConstructed = formCount->count;
		} else {
			if (!a_miscObj->HasKeywordByEditorID("VendorItemOreIngot"sv) && (a_miscObj->HasKeywordByEditorID("VendorItemClutter"sv) || a_miscObj->HasKeywordByEditorID("VendorItemTool"sv))) {
				auto model = REX::STR::TO_LOWER(a_miscObj->model);
				if (model.contains("gold") || model.contains("coin")) {
					ingot = goldIngot;
				} else if (model.contains("silver")) {
					ingot = silverIngot;
				} else if (model.contains("dwemer")) {
					ingot = dwemerIngot;
				} else if (std::ranges::any_of(ironMats, [&](const auto& str) { return model.contains(str); })) {
					ingot = ironIngot;
				}
			}
		}

		if (ingot) {
			std::int32_t numRequired = 1;

			if (numConstructed == 0) {
				auto itemWeight = a_miscObj->GetWeight();
				auto ingotWeight = ingot->GetWeight();
				if (itemWeight == 0.0f) {
					itemWeight = a_miscObj->IsGold() ? 0.01f : 0.1f;
				}
				if (ingotWeight == 0.0f) {
					ingotWeight = 0.1f;
				}
				if (itemWeight < ingotWeight) {
					numRequired = static_cast<std::int32_t>(ingotWeight / itemWeight);
				} else {
					numConstructed = static_cast<std::uint16_t>(itemWeight / ingotWeight);
				}
			}

			smelt.CreateRecipe(TYPE::kClutter, a_miscObj, ingot, numConstructed, numRequired);
		}
	}

	void Manager::Clear()
	{
		vanillaConstructibles.clear();
		vanillaConstructibles.shrink_to_fit();

		generatedConstructibles.clear();
		generatedConstructibles.shrink_to_fit();

		free_container(constructiblesMap);

		smelt.Clear();
		temper.Clear();
	}

	void Manager::Distribute()
	{
		if (const auto dataHandler = RE::TESDataHandler::GetSingleton(); dataHandler) {
			InitData();

			// patch cobjs from being shown unless player has required items?
			for (auto& cobj : vanillaConstructibles) {
				if (cobj && cobj->benchKeyword == smelt.smeltKywd) {
					const auto obj = cobj->requiredItems.GetContainerObjectAt(0);
					if (obj.has_value() && cobj->conditions.head == nullptr) {
						auto itemCountNode = new RE::TESConditionItem;
						itemCountNode->next = nullptr;
						itemCountNode->data.comparisonValue.f = static_cast<float>(obj.value()->count);
						itemCountNode->data.flags.opCode = RE::CONDITION_ITEM_DATA::OpCode::kGreaterThanOrEqualTo;
						itemCountNode->data.functionData.function = RE::FUNCTION_DATA::FunctionID::kGetItemCount;
						itemCountNode->data.functionData.params[0] = obj.value()->obj;

						cobj->conditions.head = itemCountNode;
					}
				}
			}

			constexpr auto is_valid_form = [](RE::TESForm* a_form) {
				return a_form != nullptr && a_form->GetPlayable() && !REX::STR::IS_EMPTY(a_form->GetName());
			};

			// generate recipes
			for (auto& weapon : dataHandler->GetFormArray<RE::TESObjectWEAP>()) {
				if (!is_valid_form(weapon)) {
					continue;
				}
				CreateStandardRecipes(TYPE::kWeap, weapon);
			}

			for (auto& armor : dataHandler->GetFormArray<RE::TESObjectARMO>()) {
				if (!is_valid_form(armor)) {
					continue;
				}
				if (!armor->HasKeywordByEditorID("ArmorJewelry"sv)) {
					CreateStandardRecipes(TYPE::kArmor, armor);
				} else {
					CreateJewelryRecipes(armor);
				}
			}

			for (auto& miscObj : dataHandler->GetFormArray<RE::TESObjectMISC>()) {
				if (!is_valid_form(miscObj)) {
					continue;
				}
				CreateClutterRecipes(miscObj);
			}

			auto& cobjs = dataHandler->GetFormArray<RE::BGSConstructibleObject>();
			cobjs.reserve(cobjs.size() + static_cast<std::uint32_t>(generatedConstructibles.size()));
			std::ranges::copy(generatedConstructibles, std::back_inserter(cobjs));

			REX::INFO("{:*^30}", "RESULT");
			REX::INFO("SMELT");
			REX::INFO("\t{} weapon recipes added", smelt.weapCount);
			REX::INFO("\t{} armor recipes added", smelt.armorCount);
			REX::INFO("\t{} jewelry recipes added", smelt.jewelryCount);
			REX::INFO("\t{} clutter recipes added", smelt.miscObjCount);
			REX::INFO("TEMPER");
			REX::INFO("\t{} weapon recipes added", temper.weapCount);
			REX::INFO("\t{} armor recipes added", temper.armorCount);

			Clear();
		}
	}

	RE::BGSConstructibleObject* Manager::FindConstructible(RE::BGSKeyword* a_bench, RE::TESForm* a_createdItem) const
	{
		if (const auto it = constructiblesMap.find(a_createdItem); it != constructiblesMap.end()) {
			for (const auto& cobj : it->second) {
				if (cobj->benchKeyword == a_bench) {
					return cobj;
				}
			}
		}
		return nullptr;
	}
}
