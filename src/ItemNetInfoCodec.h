#pragma once

#include <string>

#include <API/ARK/Ark.h>

namespace ExoItems
{
class ItemNetInfoHolder
{
public:
	ItemNetInfoHolder();
	~ItemNetInfoHolder();

	ItemNetInfoHolder(const ItemNetInfoHolder&) = delete;
	ItemNetInfoHolder& operator=(const ItemNetInfoHolder&) = delete;

	ItemNetInfoHolder(ItemNetInfoHolder&& other) noexcept;
	ItemNetInfoHolder& operator=(ItemNetInfoHolder&& other) noexcept;

	FItemNetInfo* Get() const;
	FItemNetInfo* operator->() const;
	explicit operator bool() const;

private:
	FItemNetInfo* item_net_info_ = nullptr;
};

class ItemNetInfoCodec
{
public:
	static ItemNetInfoHolder Allocate();
	static bool Serialize(
		FItemNetInfo* item_net_info,
		std::string* out_payload,
		std::string* out_item_name,
		std::string* out_blueprint,
		std::string* out_error);
	static bool Deserialize(const std::string& payload, FItemNetInfo* out_item_net_info, std::string* out_error);
	static std::string GetDisplayName(FItemNetInfo* item_net_info);
	static std::string GetNormalizedBlueprint(FItemNetInfo* item_net_info);
};
} // namespace ExoItems
