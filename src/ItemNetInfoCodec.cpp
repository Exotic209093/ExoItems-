#include "ItemNetInfoCodec.h"

#include <algorithm>
#include <array>
#include <utility>

#include <json.hpp>

#include "BlueprintUtils.h"
#include "Config.h"

namespace
{
using json = nlohmann::json;

constexpr size_t kItemNetInfoSize = 0x400;

std::string GetObjectPath(UObject* object)
{
	if (object == nullptr)
	{
		return {};
	}

	FString path;
	object->GetPathName(&path, nullptr);
	return path.ToString();
}

std::string GetClassPath(UClass* object_class)
{
	if (object_class == nullptr)
	{
		return {};
	}

	FString path;
	object_class->GetPathName(&path, nullptr);
	return path.ToString();
}

UClass* LoadClassByPath(const std::string& path)
{
	if (path.empty())
	{
		return nullptr;
	}

	FString path_name(path.c_str());
	return UVictoryCore::BPLoadClass(&path_name);
}

UObject* LoadObjectByPath(const std::string& path)
{
	if (path.empty())
	{
		return nullptr;
	}

	FString path_name(path.c_str());
	return UVictoryCore::BPLoadObject(&path_name);
}

json SerializeColor(const FColor& color)
{
	return json {
		{ "r", color.R },
		{ "g", color.G },
		{ "b", color.B },
		{ "a", color.A }
	};
}

void DeserializeColor(const json& value, FColor& out_color)
{
	out_color = FColor(
		static_cast<unsigned char>(value.value("r", 0)),
		static_cast<unsigned char>(value.value("g", 0)),
		static_cast<unsigned char>(value.value("b", 0)),
		static_cast<unsigned char>(value.value("a", 255)));
}

json SerializeVector(const FVector& vector)
{
	return json {
		{ "x", vector.X },
		{ "y", vector.Y },
		{ "z", vector.Z }
	};
}

void DeserializeVector(const json& value, FVector& out_vector)
{
	out_vector.X = value.value("x", 0.0f);
	out_vector.Y = value.value("y", 0.0f);
	out_vector.Z = value.value("z", 0.0f);
}

json SerializeResourceRequirement(const FCraftingResourceRequirement& requirement)
{
	return json {
		{ "base_resource_requirement", requirement.BaseResourceRequirement },
		{ "resource_item_type", GetClassPath(requirement.ResourceItemType.uClass) },
		{ "require_exact_type", requirement.bCraftingRequireExactResourceType }
	};
}

void DeserializeResourceRequirement(const json& value, FCraftingResourceRequirement& out_requirement)
{
	out_requirement.BaseResourceRequirement = value.value("base_resource_requirement", 0.0f);
	out_requirement.ResourceItemType.uClass =
		LoadClassByPath(value.value("resource_item_type", std::string()));
	out_requirement.bCraftingRequireExactResourceType = value.value("require_exact_type", false);
}

json SerializeAncestor(const FDinoAncestorsEntry& ancestor)
{
	return json {
		{ "male_name", ancestor.MaleName.ToString() },
		{ "male_id_1", ancestor.MaleDinoID1 },
		{ "male_id_2", ancestor.MaleDinoID2 },
		{ "female_name", ancestor.FemaleName.ToString() },
		{ "female_id_1", ancestor.FemaleDinoID1 },
		{ "female_id_2", ancestor.FemaleDinoID2 }
	};
}

void DeserializeAncestor(const json& value, FDinoAncestorsEntry& out_ancestor)
{
	out_ancestor.MaleName = value.value("male_name", std::string()).c_str();
	out_ancestor.MaleDinoID1 = value.value("male_id_1", 0u);
	out_ancestor.MaleDinoID2 = value.value("male_id_2", 0u);
	out_ancestor.FemaleName = value.value("female_name", std::string()).c_str();
	out_ancestor.FemaleDinoID1 = value.value("female_id_1", 0u);
	out_ancestor.FemaleDinoID2 = value.value("female_id_2", 0u);
}

json SerializeCustomItemData(const FCustomItemData& custom_data)
{
	json strings = json::array();
	for (const FString& value : custom_data.CustomDataStrings)
	{
		strings.push_back(value.ToString());
	}

	json floats = json::array();
	for (const float value : custom_data.CustomDataFloats)
	{
		floats.push_back(value);
	}

	json objects = json::array();
	for (UObject* object : custom_data.CustomDataObjects)
	{
		objects.push_back(GetObjectPath(object));
	}

	json classes = json::array();
	for (UClass* object_class : custom_data.CustomDataClasses)
	{
		classes.push_back(GetClassPath(object_class));
	}

	json names = json::array();
	for (const FName& value : custom_data.CustomDataNames)
	{
		names.push_back(value.ToString().ToString());
	}

	json byte_arrays = json::array();
	for (const FCustomItemByteArray& byte_array : custom_data.CustomDataBytes.ByteArrays)
	{
		json bytes = json::array();
		for (const unsigned char byte : byte_array.Bytes)
		{
			bytes.push_back(byte);
		}

		byte_arrays.push_back(std::move(bytes));
	}

	json doubles = json::array();
	for (const double value : custom_data.CustomDataDoubles.Doubles)
	{
		doubles.push_back(value);
	}

	return json {
		{ "name", custom_data.CustomDataName.ToString().ToString() },
		{ "strings", std::move(strings) },
		{ "floats", std::move(floats) },
		{ "objects", std::move(objects) },
		{ "classes", std::move(classes) },
		{ "names", std::move(names) },
		{ "byte_arrays", std::move(byte_arrays) },
		{ "doubles", std::move(doubles) }
	};
}

void DeserializeCustomItemData(const json& value, FCustomItemData& out_custom_data)
{
	out_custom_data.CustomDataName = FName(value.value("name", "").c_str(), EFindName::FNAME_Add);

	for (const auto& string_value : value.value("strings", json::array()))
	{
		out_custom_data.CustomDataStrings.Add(FString(string_value.get<std::string>().c_str()));
	}

	for (const auto& float_value : value.value("floats", json::array()))
	{
		out_custom_data.CustomDataFloats.Add(float_value.get<float>());
	}

	for (const auto& object_path : value.value("objects", json::array()))
	{
		out_custom_data.CustomDataObjects.Add(LoadObjectByPath(object_path.get<std::string>()));
	}

	for (const auto& class_path : value.value("classes", json::array()))
	{
		out_custom_data.CustomDataClasses.Add(LoadClassByPath(class_path.get<std::string>()));
	}

	for (const auto& name_value : value.value("names", json::array()))
	{
		out_custom_data.CustomDataNames.Add(FName(name_value.get<std::string>().c_str(), EFindName::FNAME_Add));
	}

	for (const auto& bytes_value : value.value("byte_arrays", json::array()))
	{
		FCustomItemByteArray byte_array;
		for (const auto& byte_value : bytes_value)
		{
			byte_array.Bytes.Add(static_cast<unsigned char>(byte_value.get<int>()));
		}

		out_custom_data.CustomDataBytes.ByteArrays.Add(std::move(byte_array));
	}

	for (const auto& double_value : value.value("doubles", json::array()))
	{
		out_custom_data.CustomDataDoubles.Doubles.Add(double_value.get<double>());
	}
}
} // namespace

namespace ExoItems
{
ItemNetInfoHolder::ItemNetInfoHolder()
	: item_net_info_(static_cast<FItemNetInfo*>(FMemory::Malloc(kItemNetInfoSize)))
{
	if (item_net_info_ != nullptr)
	{
		RtlSecureZeroMemory(item_net_info_, kItemNetInfoSize);
	}
}

ItemNetInfoHolder::~ItemNetInfoHolder()
{
	if (item_net_info_ != nullptr)
	{
		FMemory::Free(item_net_info_);
		item_net_info_ = nullptr;
	}
}

ItemNetInfoHolder::ItemNetInfoHolder(ItemNetInfoHolder&& other) noexcept
	: item_net_info_(other.item_net_info_)
{
	other.item_net_info_ = nullptr;
}

ItemNetInfoHolder& ItemNetInfoHolder::operator=(ItemNetInfoHolder&& other) noexcept
{
	if (this != &other)
	{
		if (item_net_info_ != nullptr)
		{
			FMemory::Free(item_net_info_);
		}

		item_net_info_ = other.item_net_info_;
		other.item_net_info_ = nullptr;
	}

	return *this;
}

FItemNetInfo* ItemNetInfoHolder::Get() const
{
	return item_net_info_;
}

FItemNetInfo* ItemNetInfoHolder::operator->() const
{
	return item_net_info_;
}

ItemNetInfoHolder::operator bool() const
{
	return item_net_info_ != nullptr;
}

ItemNetInfoHolder ItemNetInfoCodec::Allocate()
{
	return ItemNetInfoHolder();
}

bool ItemNetInfoCodec::Serialize(
	FItemNetInfo* item_net_info,
	std::string* out_payload,
	std::string* out_item_name,
	std::string* out_blueprint,
	std::string* out_error)
{
	if (item_net_info == nullptr || out_payload == nullptr || out_item_name == nullptr || out_blueprint == nullptr)
	{
		if (out_error != nullptr)
		{
			*out_error = "Invalid item serialization arguments";
		}

		return false;
	}

	const std::string normalized_blueprint = GetNormalizedBlueprint(item_net_info);
	if (normalized_blueprint.empty())
	{
		if (out_error != nullptr)
		{
			*out_error = "Unable to resolve item blueprint";
		}

		return false;
	}

	json root;
	root["schema_version"] = 1;
	root["archetype_path"] = GetClassPath(item_net_info->ItemArchetypeField().uClass);
	root["blueprint"] = normalized_blueprint;
	root["item_custom_class_path"] = GetClassPath(item_net_info->ItemCustomClassField().uClass);
	root["item_skin_template_path"] = GetClassPath(item_net_info->ItemSkinTemplateField().uClass);
	root["item_id_1"] = item_net_info->ItemIDField().ItemID1;
	root["item_id_2"] = item_net_info->ItemIDField().ItemID2;
	root["item_quantity"] = item_net_info->ItemQuantityField();
	root["custom_item_id"] = item_net_info->CustomItemIDField();
	root["slot_index"] = item_net_info->SlotIndexField();
	root["creation_time"] = static_cast<double>(item_net_info->CreationTimeField());
	root["custom_item_name"] = item_net_info->CustomItemNameField().ToString();
	root["custom_item_description"] = item_net_info->CustomItemDescriptionField().ToString();
	root["upload_earliest_valid_time"] = static_cast<double>(item_net_info->UploadEarliestValidTimeField());
	root["craft_queue"] = item_net_info->CraftQueueField();
	root["next_craft_completion_time"] = static_cast<double>(item_net_info->NextCraftCompletionTimeField());
	root["crafting_skill"] = item_net_info->CraftingSkillField();
	root["crafted_skill_bonus"] = item_net_info->CraftedSkillBonusField();
	root["crafter_character_name"] = item_net_info->CrafterCharacterNameField().ToString();
	root["crafter_tribe_name"] = item_net_info->CrafterTribeNameField().ToString();
	root["weapon_clip_ammo"] = item_net_info->WeaponClipAmmoField();
	root["item_durability"] = item_net_info->ItemDurabilityField();
	root["item_rating"] = item_net_info->ItemRatingField();
	root["expiration_time_utc"] = item_net_info->ExpirationTimeUTCField();
	root["item_quality_index"] = item_net_info->ItemQualityIndexField();
	root["next_spoiling_time"] = static_cast<double>(item_net_info->NextSpoilingTimeField());
	root["last_spoiling_time"] = static_cast<double>(item_net_info->LastSpoilingTimeField());
	root["owner_player_data_id"] = item_net_info->OwnerPlayerDataIdField();
	root["last_auto_durability_decrease_time"] = static_cast<double>(item_net_info->LastAutoDurabilityDecreaseTimeField());
	root["item_stat_clamps_multiplier"] = item_net_info->ItemStatClampsMultiplierField();
	root["original_item_drop_location"] = SerializeVector(item_net_info->OriginalItemDropLocationField());
	root["item_version"] = item_net_info->ItemVersionField();
	root["cluster_spoiling_time_utc"] = static_cast<double>(item_net_info->ClusterSpoilingTimeUTCField());
	root["egg_tamed_ineffectiveness_modifier"] = item_net_info->EggTamedIneffectivenessModifierField();
	root["egg_random_mutations_female"] = item_net_info->EggRandomMutationsFemaleField();
	root["egg_random_mutations_male"] = item_net_info->EggRandomMutationsMaleField();
	root["item_profile_version"] = item_net_info->ItemProfileVersionField();
	root["flags"] = {
		{ "is_blueprint", item_net_info->bIsBlueprint().Get() },
		{ "is_engram", item_net_info->bIsEngram().Get() },
		{ "is_custom_recipe", item_net_info->bIsCustomRecipe().Get() },
		{ "is_food_recipe", item_net_info->bIsFoodRecipe().Get() },
		{ "is_repairing", item_net_info->bIsRepairing().Get() },
		{ "allow_removal_from_inventory", item_net_info->bAllowRemovalFromInventory().Get() },
		{ "hide_from_inventory_display", item_net_info->bHideFromInventoryDisplay().Get() },
		{ "allow_removal_from_steam_inventory", item_net_info->bAllowRemovalFromSteamInventory().Get() },
		{ "from_steam_inventory", item_net_info->bFromSteamInventory().Get() },
		{ "is_from_all_clusters_inventory", item_net_info->bIsFromAllClustersInventory().Get() },
		{ "force_prevent_grinding", item_net_info->bForcePreventGrinding().Get() },
		{ "is_equipped", item_net_info->bIsEquipped().Get() },
		{ "is_slot", item_net_info->bIsSlot().Get() },
		{ "is_initial_item", item_net_info->bIsInitialItem().Get() }
	};

	json steam_ids = json::array();
	for (const unsigned __int64 steam_user_item_id : item_net_info->SteamUserItemIDField())
	{
		steam_ids.push_back(steam_user_item_id);
	}
	root["steam_user_item_ids"] = std::move(steam_ids);

	json item_stat_values = json::array();
	for (int index = 0; index < 8; ++index)
	{
		item_stat_values.push_back(item_net_info->ItemStatValuesField()()[index]);
	}
	root["item_stat_values"] = std::move(item_stat_values);

	json item_color_ids = json::array();
	for (int index = 0; index < 6; ++index)
	{
		item_color_ids.push_back(item_net_info->ItemColorIDField()()[index]);
	}
	root["item_color_ids"] = std::move(item_color_ids);

	json pre_skin_item_color_ids = json::array();
	for (int index = 0; index < 6; ++index)
	{
		pre_skin_item_color_ids.push_back(item_net_info->PreSkinItemColorIDField()()[index]);
	}
	root["pre_skin_item_color_ids"] = std::move(pre_skin_item_color_ids);

	json egg_level_points = json::array();
	for (int index = 0; index < 12; ++index)
	{
		egg_level_points.push_back(item_net_info->EggNumberOfLevelUpPointsAppliedField()()[index]);
	}
	root["egg_level_up_points"] = std::move(egg_level_points);

	json egg_color_set_indices = json::array();
	for (int index = 0; index < 6; ++index)
	{
		egg_color_set_indices.push_back(item_net_info->EggColorSetIndicesField()()[index]);
	}
	root["egg_color_set_indices"] = std::move(egg_color_set_indices);

	json custom_item_datas = json::array();
	for (const FCustomItemData& custom_data : item_net_info->CustomItemDatasField())
	{
		custom_item_datas.push_back(SerializeCustomItemData(custom_data));
	}
	root["custom_item_datas"] = std::move(custom_item_datas);

	json custom_item_colors = json::array();
	for (const FColor& color : item_net_info->CustomItemColorsField())
	{
		custom_item_colors.push_back(SerializeColor(color));
	}
	root["custom_item_colors"] = std::move(custom_item_colors);

	json custom_resource_requirements = json::array();
	for (const FCraftingResourceRequirement& requirement : item_net_info->CustomResourceRequirementsField())
	{
		custom_resource_requirements.push_back(SerializeResourceRequirement(requirement));
	}
	root["custom_resource_requirements"] = std::move(custom_resource_requirements);

	json egg_dino_ancestors = json::array();
	for (const FDinoAncestorsEntry& ancestor : item_net_info->EggDinoAncestorsField())
	{
		egg_dino_ancestors.push_back(SerializeAncestor(ancestor));
	}
	root["egg_dino_ancestors"] = std::move(egg_dino_ancestors);

	json egg_dino_ancestors_male = json::array();
	for (const FDinoAncestorsEntry& ancestor : item_net_info->EggDinoAncestorsMaleField())
	{
		egg_dino_ancestors_male.push_back(SerializeAncestor(ancestor));
	}
	root["egg_dino_ancestors_male"] = std::move(egg_dino_ancestors_male);

	*out_payload = root.dump();
	*out_item_name = GetDisplayName(item_net_info);
	*out_blueprint = normalized_blueprint;
	if (out_error != nullptr)
	{
		out_error->clear();
	}

	return true;
}

bool ItemNetInfoCodec::Deserialize(const std::string& payload, FItemNetInfo* out_item_net_info, std::string* out_error)
{
	if (out_item_net_info == nullptr)
	{
		if (out_error != nullptr)
		{
			*out_error = "Invalid deserialization target";
		}

		return false;
	}

	json root;
	try
	{
		root = json::parse(payload);
	}
	catch (const std::exception& exception)
	{
		if (out_error != nullptr)
		{
			*out_error = exception.what();
		}

		return false;
	}

	out_item_net_info->ItemArchetypeField().uClass = LoadClassByPath(root.value("archetype_path", std::string()));
	if (out_item_net_info->ItemArchetypeField().uClass == nullptr)
	{
		if (out_error != nullptr)
		{
			*out_error = "Unable to load item archetype";
		}

		return false;
	}

	out_item_net_info->ItemCustomClassField().uClass =
		LoadClassByPath(root.value("item_custom_class_path", std::string()));
	out_item_net_info->ItemSkinTemplateField().uClass =
		LoadClassByPath(root.value("item_skin_template_path", std::string()));
	out_item_net_info->ItemIDField().ItemID1 = root.value("item_id_1", 0u);
	out_item_net_info->ItemIDField().ItemID2 = root.value("item_id_2", 0u);
	out_item_net_info->ItemQuantityField() = root.value("item_quantity", 0u);
	out_item_net_info->CustomItemIDField() = root.value("custom_item_id", 0);
	out_item_net_info->SlotIndexField() = root.value("slot_index", 0);
	out_item_net_info->CreationTimeField() = root.value("creation_time", 0.0);
	out_item_net_info->CustomItemNameField() = root.value("custom_item_name", std::string()).c_str();
	out_item_net_info->CustomItemDescriptionField() = root.value("custom_item_description", std::string()).c_str();
	out_item_net_info->UploadEarliestValidTimeField() = root.value("upload_earliest_valid_time", 0.0);
	out_item_net_info->CraftQueueField() = static_cast<unsigned short>(root.value("craft_queue", 0));
	out_item_net_info->NextCraftCompletionTimeField() = root.value("next_craft_completion_time", 0.0);
	out_item_net_info->CraftingSkillField() = root.value("crafting_skill", 0.0f);
	out_item_net_info->CraftedSkillBonusField() = root.value("crafted_skill_bonus", 0.0f);
	out_item_net_info->CrafterCharacterNameField() = root.value("crafter_character_name", std::string()).c_str();
	out_item_net_info->CrafterTribeNameField() = root.value("crafter_tribe_name", std::string()).c_str();
	out_item_net_info->WeaponClipAmmoField() = root.value("weapon_clip_ammo", 0u);
	out_item_net_info->ItemDurabilityField() = root.value("item_durability", 0.0f);
	out_item_net_info->ItemRatingField() = root.value("item_rating", 0.0f);
	out_item_net_info->ExpirationTimeUTCField() = root.value("expiration_time_utc", 0u);
	out_item_net_info->ItemQualityIndexField() = static_cast<char>(root.value("item_quality_index", 0));
	out_item_net_info->NextSpoilingTimeField() = root.value("next_spoiling_time", 0.0);
	out_item_net_info->LastSpoilingTimeField() = root.value("last_spoiling_time", 0.0);
	out_item_net_info->OwnerPlayerDataIdField() = root.value("owner_player_data_id", 0ull);
	out_item_net_info->LastAutoDurabilityDecreaseTimeField() =
		root.value("last_auto_durability_decrease_time", 0.0);
	out_item_net_info->ItemStatClampsMultiplierField() = root.value("item_stat_clamps_multiplier", 0.0f);
	DeserializeVector(root.value("original_item_drop_location", json::object()), out_item_net_info->OriginalItemDropLocationField());
	out_item_net_info->ItemVersionField() = static_cast<char>(root.value("item_version", 0));
	out_item_net_info->ClusterSpoilingTimeUTCField() = root.value("cluster_spoiling_time_utc", 0.0);
	out_item_net_info->EggTamedIneffectivenessModifierField() = root.value("egg_tamed_ineffectiveness_modifier", 0.0f);
	out_item_net_info->EggRandomMutationsFemaleField() = root.value("egg_random_mutations_female", 0);
	out_item_net_info->EggRandomMutationsMaleField() = root.value("egg_random_mutations_male", 0);
	out_item_net_info->ItemProfileVersionField() = static_cast<char>(root.value("item_profile_version", 0));

	const json flags = root.value("flags", json::object());
	out_item_net_info->bIsBlueprint().Set(flags.value("is_blueprint", false));
	out_item_net_info->bIsEngram().Set(flags.value("is_engram", false));
	out_item_net_info->bIsCustomRecipe().Set(flags.value("is_custom_recipe", false));
	out_item_net_info->bIsFoodRecipe().Set(flags.value("is_food_recipe", false));
	out_item_net_info->bIsRepairing().Set(flags.value("is_repairing", false));
	out_item_net_info->bAllowRemovalFromInventory().Set(flags.value("allow_removal_from_inventory", true));
	out_item_net_info->bHideFromInventoryDisplay().Set(flags.value("hide_from_inventory_display", false));
	out_item_net_info->bAllowRemovalFromSteamInventory().Set(flags.value("allow_removal_from_steam_inventory", true));
	out_item_net_info->bFromSteamInventory().Set(flags.value("from_steam_inventory", false));
	out_item_net_info->bIsFromAllClustersInventory().Set(flags.value("is_from_all_clusters_inventory", false));
	out_item_net_info->bForcePreventGrinding().Set(flags.value("force_prevent_grinding", false));
	out_item_net_info->bIsEquipped().Set(flags.value("is_equipped", false));
	out_item_net_info->bIsSlot().Set(flags.value("is_slot", false));
	out_item_net_info->bIsInitialItem().Set(flags.value("is_initial_item", false));

	for (const auto& steam_id : root.value("steam_user_item_ids", json::array()))
	{
		out_item_net_info->SteamUserItemIDField().Add(steam_id.get<unsigned __int64>());
	}

	const json item_stat_values = root.value("item_stat_values", json::array());
	for (size_t index = 0; index < item_stat_values.size() && index < 8; ++index)
	{
		out_item_net_info->ItemStatValuesField()()[static_cast<int>(index)] =
			static_cast<unsigned short>(item_stat_values[index].get<int>());
	}

	const json item_color_ids = root.value("item_color_ids", json::array());
	for (size_t index = 0; index < item_color_ids.size() && index < 6; ++index)
	{
		out_item_net_info->ItemColorIDField()()[static_cast<int>(index)] =
			static_cast<short>(item_color_ids[index].get<int>());
	}

	const json pre_skin_item_color_ids = root.value("pre_skin_item_color_ids", json::array());
	for (size_t index = 0; index < pre_skin_item_color_ids.size() && index < 6; ++index)
	{
		out_item_net_info->PreSkinItemColorIDField()()[static_cast<int>(index)] =
			static_cast<short>(pre_skin_item_color_ids[index].get<int>());
	}

	const json egg_level_up_points = root.value("egg_level_up_points", json::array());
	for (size_t index = 0; index < egg_level_up_points.size() && index < 12; ++index)
	{
		out_item_net_info->EggNumberOfLevelUpPointsAppliedField()()[static_cast<int>(index)] =
			static_cast<char>(egg_level_up_points[index].get<int>());
	}

	const json egg_color_set_indices = root.value("egg_color_set_indices", json::array());
	for (size_t index = 0; index < egg_color_set_indices.size() && index < 6; ++index)
	{
		out_item_net_info->EggColorSetIndicesField()()[static_cast<int>(index)] =
			static_cast<char>(egg_color_set_indices[index].get<int>());
	}

	for (const auto& custom_data_value : root.value("custom_item_datas", json::array()))
	{
		FCustomItemData custom_data {};
		DeserializeCustomItemData(custom_data_value, custom_data);
		out_item_net_info->CustomItemDatasField().Add(std::move(custom_data));
	}

	for (const auto& color_value : root.value("custom_item_colors", json::array()))
	{
		FColor color {};
		DeserializeColor(color_value, color);
		out_item_net_info->CustomItemColorsField().Add(color);
	}

	for (const auto& resource_value : root.value("custom_resource_requirements", json::array()))
	{
		FCraftingResourceRequirement requirement {};
		DeserializeResourceRequirement(resource_value, requirement);
		out_item_net_info->CustomResourceRequirementsField().Add(requirement);
	}

	for (const auto& ancestor_value : root.value("egg_dino_ancestors", json::array()))
	{
		FDinoAncestorsEntry ancestor {};
		DeserializeAncestor(ancestor_value, ancestor);
		out_item_net_info->EggDinoAncestorsField().Add(ancestor);
	}

	for (const auto& ancestor_value : root.value("egg_dino_ancestors_male", json::array()))
	{
		FDinoAncestorsEntry ancestor {};
		DeserializeAncestor(ancestor_value, ancestor);
		out_item_net_info->EggDinoAncestorsMaleField().Add(ancestor);
	}

	if (out_error != nullptr)
	{
		out_error->clear();
	}

	return true;
}

std::string ItemNetInfoCodec::GetDisplayName(FItemNetInfo* item_net_info)
{
	if (item_net_info == nullptr)
	{
		return "Unknown Item";
	}

	const std::string custom_name = item_net_info->CustomItemNameField().ToString();
	if (!custom_name.empty())
	{
		return custom_name;
	}

	const std::string blueprint = GetNormalizedBlueprint(item_net_info);
	return blueprint.empty() ? "Unknown Item" : blueprint;
}

std::string ItemNetInfoCodec::GetNormalizedBlueprint(FItemNetInfo* item_net_info)
{
	if (item_net_info == nullptr || item_net_info->ItemArchetypeField().uClass == nullptr)
	{
		return {};
	}

	return BlueprintUtils::GetItemClassBlueprint(item_net_info->ItemArchetypeField()).value_or(std::string());
}
} // namespace ExoItems
