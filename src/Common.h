#pragma once

namespace RE
{
	FormID   LookupFormID(FormID a_rawFormID, std::string_view a_modName);
	TESForm* LookupForm(FormID a_rawFormID, std::string_view a_modName);
	void     ClearFileCache();

	std::variant<RE::TESForm*, std::string> ParseFormType(const std::string& a_str);
	RE::TESForm*                            ParseForm(const std::string& a_str);
}

namespace CRAFT
{
	enum class TYPE
	{
		kArmor = 0,
		kWeap,
		kJewel,
		kClutter
	};

	struct FormCount
	{
		FormCount() = default;
		FormCount(RE::TESForm* a_form, std::uint16_t a_count);
		explicit FormCount(RE::TESForm* a_form);

		// members
		RE::TESForm*  form;
		std::uint16_t count;
	};

	using RawMap = frozen::map<std::string_view, std::string_view, 61>;  // keyword/material
	using FormIDMap = Map<RE::FormID, FormCount>;

	struct KeywordMap
	{
		void                     Init(const RawMap& a_rawMap);
		std::optional<FormCount> GetData(RE::TESBoundObject* a_form);

		// members
		StringMap<FormCount> map{};
	};

	class CraftingBase
	{
	public:
		void LoadBlackList(const CSimpleIniA& ini, const char* a_type);
		void LoadINIData(const CSimpleIniA& ini, const char* a_type);

		void InitData(const RawMap& a_rawMap);

		bool IsBlacklisted(RE::TESBoundObject* a_item) const;

		void Clear();

		// members
		std::vector<std::string> customINIData;
		KeywordMap               keywordMap;
		FormIDMap                formidMap;
		std::vector<std::string> blackList;
		Set<RE::FormID>          blackListForms;

	private:
		void InitINIData();
		void InitBlackList();
	};
}
