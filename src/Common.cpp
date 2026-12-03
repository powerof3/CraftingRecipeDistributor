#include "Common.h"

namespace RE
{
	inline static StringMap<const RE::TESFile*> fileCache;

	RE::FormID LookupFormID(RE::FormID a_rawFormID, std::string_view a_modName)
	{
		auto [it, result] = fileCache.try_emplace(a_modName, nullptr);
		if (result) {
			it->second = RE::TESDataHandler::GetSingleton()->LookupModByName(a_modName);
		}

		const auto file = it->second;
		if (!file || file->compileIndex == 0xFF) {
			return 0;
		}

		FormID formID = file->compileIndex << (3 * 8);
		formID += file->smallFileCompileIndex << ((1 * 8) + 4);
		formID += a_rawFormID & (file->IsLight() ? 0xFFF : 0xFFFFFF);

		return formID;
	}

	TESForm* LookupForm(FormID a_rawFormID, std::string_view a_modName)
	{
		return TESForm::LookupByID(LookupFormID(a_rawFormID, a_modName));
	}

	void ClearFileCache()
	{
		free_container(fileCache);
	}
	
	std::variant<RE::TESForm*, std::string> ParseFormType(const std::string& a_str)
	{
		if (a_str.contains(" ~ ")) {
			if (auto formIDpair = REX::STR::SPLIT(a_str, " ~ "); !formIDpair.empty()) {
				auto        formID = REX::STR::TO_NUM<RE::FormID>(formIDpair[0], true);
				const auto& esp = formIDpair[1];

				if (g_mergeMapperInterface) {
					const auto [mergedModName, mergedFormID] = g_mergeMapperInterface->GetNewFormID(esp.c_str(), formID);
					return RE::LookupForm(mergedFormID, mergedModName);
				} else {
					return RE::LookupForm(formID, esp);
				}
			}
		} else if (REX::STR::IS_ONLY_HEX(a_str)) {
			return RE::TESForm::LookupByID(REX::STR::TO_NUM<RE::FormID>(a_str, true));
		}

		return a_str;
	}

	RE::TESForm* ParseForm(const std::string& a_str)
	{
		RE::TESForm* form = nullptr;

		std::visit(overload{
					   [&](RE::TESForm* a_form) {
						   form = a_form;
					   },
					   [&](const std::string& edid) {
						   form = RE::TESForm::LookupByEditorID(edid);
					   } },
			ParseFormType(a_str));

		return form;
	}
}

namespace CRAFT
{
	FormCount::FormCount(RE::TESForm* a_form, std::uint16_t a_count) :
		form(a_form),
		count(a_count)
	{}

	FormCount::FormCount(RE::TESForm* a_form) :
		FormCount(a_form, 0)
	{}

	void KeywordMap::Init(const RawMap& a_rawMap)
	{
		for (const auto& [keyword, edidID] : a_rawMap) {
			if (auto form = RE::TESForm::LookupByEditorID(edidID)) {
				map.insert_or_assign(keyword, FormCount(form));
			}
		}
	}

	std::optional<FormCount> KeywordMap::GetData(RE::TESBoundObject* a_form)
	{
		std::optional<FormCount> formCount = std::nullopt;

		if (const auto keywordForm = a_form->As<RE::BGSKeywordForm>()) {
			if (keywordForm->keywords && keywordForm->numKeywords > 0) {
				std::span keywords(keywordForm->keywords, keywordForm->numKeywords);
				for (auto& keyword : keywords | std::views::reverse) {
					if (auto result = map.find(keyword->GetFormEditorID()); result != map.end()) {
						return result->second;
					}
				}
			}
		}

		return formCount;
	}

	void CraftingBase::LoadBlackList(const CSimpleIniA& ini, const char* a_type)
	{
		CSimpleIniA::TNamesDepend keys;
		ini.GetAllKeys(a_type, keys);
		for (const auto& key : keys) {
			blackList.emplace_back(REX::STR::TRIM_COPY(key.pItem));
		}
		REX::INFO("\t\t{} entries : {}", a_type, keys.size());
	}

	void CraftingBase::LoadINIData(const CSimpleIniA& ini, const char* a_type)
	{
		CSimpleIniA::TNamesDepend values;
		ini.GetAllValues(a_type, "Recipe", values);
		values.sort(CSimpleIniA::Entry::LoadOrder());

		if (const auto size = values.size(); size > 0) {
			REX::INFO("\t\t{} entries : {}", a_type, size);

			customINIData.reserve(values.size());
			for (auto& value : values) {
				customINIData.emplace_back(value.pItem);
			}
		} else {
			REX::ERROR("\t\t{} entries: 0", a_type);
		}
	}

	void CraftingBase::InitINIData()
	{
		for (const auto& value : customINIData) {
			auto sections = REX::STR::SPLIT(value, "|");
			std::ranges::for_each(sections, [](auto& str) { REX::STR::TRIM(str); });

			//[FORMID ~ ESP]
			RE::TESForm* createdItem = nullptr;
			if (!sections.empty()) {
				createdItem = RE::ParseForm(sections[0]);
			}

			if (!createdItem) {
				continue;
			}

			//COUNT
			std::uint16_t count = 0;
			if (sections.size() > 2) {
				count = REX::STR::TO_NUM<std::uint16_t>(sections[2]);
			}

			//KEYWORDS
			if (sections.size() > 1) {
				auto split_str = REX::STR::SPLIT(sections[1], ",");
				std::ranges::for_each(split_str, [](auto& str) { REX::STR::TRIM(str); });

				auto formCount = FormCount(createdItem, count);

				for (const auto& str : split_str) {
					std::visit(overload{
								   [&](const RE::TESForm* a_item) {
									   if (a_item) {
										   if (a_item->Is(RE::FormType::Keyword)) {
											   keywordMap.map[a_item->GetFormEditorID()] = formCount;
										   } else {
											   formidMap[a_item->GetFormID()] = formCount;										   
										   }
									   }
								   },
								   [&](const std::string& edid) {
									   if (auto form = RE::TESForm::LookupByEditorID(edid); form && form->IsNot(RE::FormType::Keyword)) {
										   formidMap[form->GetFormID()] = formCount;
									   } else {
										   keywordMap.map[edid] = formCount;
									   }
								   } },
						RE::ParseFormType(str));
				}
			}
		}
	}

	void CraftingBase::InitBlackList()
	{
		std::erase_if(blackList, [&](const auto& entry) {
			if (auto item = RE::ParseForm(entry); item && item->IsNot(RE::FormType::Keyword)) {
				blackListForms.emplace(item->GetFormID());
				return true;
			}
			return false;
		});
	}

	void CraftingBase::InitData(const RawMap& a_rawMap)
	{
		keywordMap.Init(a_rawMap);

		InitINIData();
		InitBlackList();
	}

	bool CraftingBase::IsBlacklisted(RE::TESBoundObject* a_item) const
	{
		return !blackListForms.empty() && blackListForms.contains(a_item->GetFormID()) || !blackList.empty() && a_item->HasAnyKeywordByEditorID(blackList);
	}

	void CraftingBase::Clear()
	{
		customINIData.clear();
		customINIData.shrink_to_fit();

		free_container(keywordMap.map);
		free_container(formidMap);

		blackList.clear();
		blackList.shrink_to_fit();

		free_container(blackListForms);
	}
}
