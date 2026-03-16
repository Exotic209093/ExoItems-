#include "BlueprintUtils.h"

#include <algorithm>
#include <cctype>

#include "Config.h"

namespace ExoItems
{
std::string BlueprintUtils::ToLowerAscii(std::string value)
{
	std::transform(value.begin(), value.end(), value.begin(), [](unsigned char character)
	{
		return static_cast<char>(std::tolower(character));
	});

	return value;
}

bool BlueprintUtils::IsTekBlueprint(const std::string& blueprint)
{
	const std::string lowered = ToLowerAscii(blueprint);
	return lowered.find("/tek") != std::string::npos || lowered.find("_tek") != std::string::npos;
}

std::optional<std::string> BlueprintUtils::GetItemBlueprint(UPrimalItem* item)
{
	if (item == nullptr || item->ClassField() == nullptr)
	{
		return std::nullopt;
	}

	FString class_path;
	item->ClassField()->GetPathName(&class_path, nullptr);

	std::string error;
	const std::string normalized = ConfigService::NormalizeBlueprintPath(class_path.ToString(), &error);
	return error.empty() ? std::optional<std::string>(normalized) : std::nullopt;
}

std::optional<std::string> BlueprintUtils::GetItemClassBlueprint(TSubclassOf<UPrimalItem> item_class)
{
	if (item_class.uClass == nullptr)
	{
		return std::nullopt;
	}

	FString class_path;
	item_class.uClass->GetPathName(&class_path, nullptr);

	std::string error;
	const std::string normalized = ConfigService::NormalizeBlueprintPath(class_path.ToString(), &error);
	return error.empty() ? std::optional<std::string>(normalized) : std::nullopt;
}

std::string BlueprintUtils::GetItemDisplayName(UPrimalItem* item)
{
	if (item == nullptr)
	{
		return "Unknown Item";
	}

	FString short_name;
	item->GetItemShortName(&short_name);
	const std::string resolved = short_name.ToString();
	if (!resolved.empty())
	{
		return resolved;
	}

	const auto blueprint = GetItemBlueprint(item);
	return blueprint.has_value() ? *blueprint : "Unknown Item";
}

std::string BlueprintUtils::GetBlueprintDisplayName(TSubclassOf<UPrimalItem> item_class)
{
	if (item_class.uClass == nullptr)
	{
		return "Unknown Item";
	}

	FString path_name;
	item_class.uClass->GetPathName(&path_name, nullptr);
	return path_name.ToString();
}
} // namespace ExoItems
