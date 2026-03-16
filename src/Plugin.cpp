#include "Plugin.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

#include <Logger/Logger.h>

namespace
{
constexpr auto kPluginName = "ExoItems";
constexpr auto kUploadChatCommand = "/upload";
constexpr auto kDownloadChatCommand = "/download";
constexpr auto kReloadCommandName = "ExoItems.Reload";
constexpr auto kValidateCommandName = "ExoItems.Validate";
constexpr auto kListCommandName = "ExoItems.List";
constexpr auto kResolveCommandName = "ExoItems.Resolve";
constexpr auto kExplainCommandName = "ExoItems.Explain";
constexpr auto kGroupsCommandName = "ExoItems.Groups";
constexpr auto kPendingUploadsCommandName = "ExoItems.PendingUploads";

DECLARE_HOOK(UPrimalInventoryComponent_GetItemWeightMultiplier, float, UPrimalInventoryComponent*, UPrimalItem*);
DECLARE_HOOK(UPrimalInventoryComponent_NotifyItemAdded, void, UPrimalInventoryComponent*, UPrimalItem*, bool);
DECLARE_HOOK(UPrimalInventoryComponent_AllowAddInventoryItem, bool, UPrimalInventoryComponent*, UPrimalItem*, int*, bool);
DECLARE_HOOK(UPrimalInventoryComponent_RemoteInventoryAllowAddItems, bool, UPrimalInventoryComponent*, AShooterPlayerController*, UPrimalItem*, int*, bool);
DECLARE_HOOK(UPrimalItem_AllowUseInInventory, bool, UPrimalItem*, bool, AShooterPlayerController*, bool);
DECLARE_HOOK(UPrimalItem_CanCraft, bool, UPrimalItem*);
DECLARE_HOOK(UPrimalItem_FinishCraftingBlueprint, UPrimalItem*, UPrimalItem*);
DECLARE_HOOK(UPrimalItem_GetItemDescription, FString*, UPrimalItem*, FString*, bool, AShooterPlayerController*);
DECLARE_HOOK(AShooterPlayerController_ServerAddItemToArkInventory, void, AShooterPlayerController*, UPrimalInventoryComponent*, FItemNetID, int);
DECLARE_HOOK(AShooterPlayerState_ServerRequestApplyEngramPoints, void, AShooterPlayerState*, TSubclassOf<UPrimalItem>);
DECLARE_HOOK(AShooterPlayerState_AddEngramBlueprintToPlayerInventory, void, AShooterPlayerState*, UPrimalInventoryComponent*, TSubclassOf<UPrimalItem>);

template <typename T>
void RegisterHookIfAvailable(const std::string& hook_name, LPVOID detour, T** original)
{
	if (ArkApi::GetHooks().SetHook(hook_name, detour, original))
	{
		Log::GetLog()->info("Registered hook '{}'", hook_name);
	}
	else
	{
		Log::GetLog()->warn("Failed to register hook '{}'; feature will be inactive", hook_name);
	}
}

std::vector<std::string> ParseCommandArguments(FString* command)
{
	std::vector<std::string> arguments;
	if (command == nullptr)
	{
		return arguments;
	}

	TArray<FString> parsed;
	command->ParseIntoArrayWS(parsed, nullptr, true);

	for (int32 index = 1; index < parsed.Num(); ++index)
	{
		arguments.push_back(parsed[index].ToString());
	}

	return arguments;
}

bool TryParsePositivePage(const std::string& value, int& page)
{
	if (value.empty())
	{
		return false;
	}

	const bool is_numeric = std::all_of(value.begin(), value.end(), [](unsigned char character)
	{
		return std::isdigit(character) != 0;
	});

	if (!is_numeric)
	{
		return false;
	}

	page = std::stoi(value);
	return page > 0;
}

FString BuildListUsageReply()
{
	return FString("Usage: ExoItems.List [filter] [page]");
}

FString BuildResolveUsageReply()
{
	return FString("Usage: ExoItems.Resolve <blueprint>");
}

FString BuildExplainUsageReply()
{
	return FString("Usage: ExoItems.Explain <blueprint> [steamid]");
}

FString BuildGroupsUsageReply()
{
	return FString("Usage: ExoItems.Groups <steamid>");
}

FString BuildPendingUploadsUsageReply()
{
	return FString("Usage: ExoItems.PendingUploads <steamid>");
}

float __fastcall Hook_UPrimalInventoryComponent_GetItemWeightMultiplier(UPrimalInventoryComponent* inventory, UPrimalItem* item)
{
	static_cast<void>(inventory);
	const float base_multiplier = UPrimalInventoryComponent_GetItemWeightMultiplier_original(inventory, item);
	return ExoItems::ExoItemsPlugin::Get().ModifyItemWeight(item, base_multiplier);
}

void __fastcall Hook_UPrimalInventoryComponent_NotifyItemAdded(
	UPrimalInventoryComponent* inventory,
	UPrimalItem* item,
	bool equipped_item)
{
	UPrimalInventoryComponent_NotifyItemAdded_original(inventory, item, equipped_item);
	ExoItems::ExoItemsPlugin::Get().OnItemAdded(item);
}

bool __fastcall Hook_UPrimalInventoryComponent_AllowAddInventoryItem(
	UPrimalInventoryComponent* inventory,
	UPrimalItem* item,
	int* requested_quantity,
	bool only_add_all)
{
	if (!ExoItems::ExoItemsPlugin::Get().AllowInventoryAdd(
		inventory,
		item,
		inventory != nullptr ? inventory->GetOwnerController() : nullptr))
	{
		return false;
	}

	return UPrimalInventoryComponent_AllowAddInventoryItem_original(inventory, item, requested_quantity, only_add_all);
}

bool __fastcall Hook_UPrimalInventoryComponent_RemoteInventoryAllowAddItems(
	UPrimalInventoryComponent* inventory,
	AShooterPlayerController* player_controller,
	UPrimalItem* item,
	int* quantity_override,
	bool requested_by_player)
{
	if (!ExoItems::ExoItemsPlugin::Get().AllowRemoteAdd(inventory, item, player_controller))
	{
		return false;
	}

	return UPrimalInventoryComponent_RemoteInventoryAllowAddItems_original(
		inventory,
		player_controller,
		item,
		quantity_override,
		requested_by_player);
}

bool __fastcall Hook_UPrimalItem_AllowUseInInventory(
	UPrimalItem* item,
	bool is_remote_inventory,
	AShooterPlayerController* player_controller,
	bool dont_check_actor)
{
	if (!ExoItems::ExoItemsPlugin::Get().AllowUseInInventory(item, player_controller))
	{
		return false;
	}

	return UPrimalItem_AllowUseInInventory_original(item, is_remote_inventory, player_controller, dont_check_actor);
}

bool __fastcall Hook_UPrimalItem_CanCraft(UPrimalItem* item)
{
	if (!ExoItems::ExoItemsPlugin::Get().CanCraft(item))
	{
		return false;
	}

	return UPrimalItem_CanCraft_original(item);
}

UPrimalItem* __fastcall Hook_UPrimalItem_FinishCraftingBlueprint(UPrimalItem* item)
{
	const int previous_remaining = item != nullptr ? item->BlueprintAllowMaxCraftingsField() : 0;
	UPrimalItem* crafted_item = UPrimalItem_FinishCraftingBlueprint_original(item);
	ExoItems::ExoItemsPlugin::Get().OnCraftFinished(item, previous_remaining);
	return crafted_item;
}

FString* __fastcall Hook_UPrimalItem_GetItemDescription(
	UPrimalItem* item,
	FString* result,
	bool get_long_description,
	AShooterPlayerController* player_controller)
{
	FString* description = UPrimalItem_GetItemDescription_original(item, result, get_long_description, player_controller);
	ExoItems::ExoItemsPlugin::Get().AppendCraftInfo(item, description);
	return description;
}

void __fastcall Hook_AShooterPlayerController_ServerAddItemToArkInventory(
	AShooterPlayerController* player_controller,
	UPrimalInventoryComponent* inventory,
	FItemNetID item_id,
	int requested_quantity)
{
	static_cast<void>(requested_quantity);

	if (!ExoItems::ExoItemsPlugin::Get().AllowArkTributeUpload(player_controller, inventory, item_id))
	{
		return;
	}

	AShooterPlayerController_ServerAddItemToArkInventory_original(player_controller, inventory, item_id, requested_quantity);
}

void __fastcall Hook_AShooterPlayerState_ServerRequestApplyEngramPoints(
	AShooterPlayerState* player_state,
	TSubclassOf<UPrimalItem> item_class)
{
	if (!ExoItems::ExoItemsPlugin::Get().AllowEngramUnlock(player_state, item_class))
	{
		return;
	}

	AShooterPlayerState_ServerRequestApplyEngramPoints_original(player_state, item_class);
}

void __fastcall Hook_AShooterPlayerState_AddEngramBlueprintToPlayerInventory(
	AShooterPlayerState* player_state,
	UPrimalInventoryComponent* inventory,
	TSubclassOf<UPrimalItem> item_class)
{
	if (!ExoItems::ExoItemsPlugin::Get().AllowEngramInventoryAddition(player_state, item_class))
	{
		return;
	}

	AShooterPlayerState_AddEngramBlueprintToPlayerInventory_original(player_state, inventory, item_class);
}
} // namespace

namespace ExoItems
{
ExoItemsPlugin& ExoItemsPlugin::Get()
{
	static ExoItemsPlugin instance;
	return instance;
}

ExoItemsPlugin::ExoItemsPlugin()
	: rule_service_(std::filesystem::path("ArkApi") / "Plugins" / kPluginName / "config.json")
{
}

void ExoItemsPlugin::Load()
{
	if (loaded_)
	{
		return;
	}

	RegisterCommands();
	RegisterHooks();
	rule_service_.LoadInitialConfig();
	loaded_ = true;

	Log::GetLog()->info("{} plugin loaded", kPluginName);
}

void ExoItemsPlugin::Unload()
{
	if (!loaded_)
	{
		return;
	}

	rule_service_.Shutdown();
	UnregisterHooks();
	UnregisterCommands();
	loaded_ = false;

	Log::GetLog()->info("{} plugin unloaded", kPluginName);
}

float ExoItemsPlugin::ModifyItemWeight(UPrimalItem* item, const float base_multiplier) const
{
	return rule_service_.ApplyWeightScale(item, base_multiplier);
}

void ExoItemsPlugin::OnItemAdded(UPrimalItem* item)
{
	rule_service_.OnItemAdded(item);
}

bool ExoItemsPlugin::AllowInventoryAdd(
	UPrimalInventoryComponent* inventory,
	UPrimalItem* item,
	AShooterPlayerController* initiator) const
{
	return rule_service_.AllowInventoryAdd(inventory, item, initiator);
}

bool ExoItemsPlugin::AllowRemoteAdd(
	UPrimalInventoryComponent* inventory,
	UPrimalItem* item,
	AShooterPlayerController* initiator) const
{
	return rule_service_.AllowRemoteAdd(inventory, item, initiator);
}

bool ExoItemsPlugin::AllowUseInInventory(UPrimalItem* item, AShooterPlayerController* initiator) const
{
	return rule_service_.AllowUseInInventory(item, initiator);
}

bool ExoItemsPlugin::AllowArkTributeUpload(
	AShooterPlayerController* player_controller,
	UPrimalInventoryComponent* inventory,
	const FItemNetID item_id) const
{
	return rule_service_.AllowArkTributeUpload(player_controller, inventory, item_id);
}

bool ExoItemsPlugin::AllowEngramUnlock(AShooterPlayerState* player_state, TSubclassOf<UPrimalItem> item_class) const
{
	return rule_service_.AllowEngramUnlock(player_state, item_class);
}

bool ExoItemsPlugin::AllowEngramInventoryAddition(
	AShooterPlayerState* player_state,
	TSubclassOf<UPrimalItem> item_class) const
{
	return rule_service_.AllowEngramInventoryAddition(player_state, item_class);
}

bool ExoItemsPlugin::CanCraft(UPrimalItem* item)
{
	return rule_service_.CanCraft(item);
}

void ExoItemsPlugin::OnCraftFinished(UPrimalItem* item, const int previous_remaining)
{
	rule_service_.OnCraftFinished(item, previous_remaining);
}

void ExoItemsPlugin::AppendCraftInfo(UPrimalItem* item, FString* description) const
{
	rule_service_.AppendCraftInfo(item, description);
}

void ExoItemsPlugin::HandleReloadConsoleCommand(APlayerController* player_controller, FString* command)
{
	static_cast<void>(command);
	ReplyToConsole(player_controller, rule_service_.ReloadConfig());
}

void ExoItemsPlugin::HandleUploadChatCommand(
	AShooterPlayerController* player_controller,
	FString* message,
	const EChatSendMode::Type mode)
{
	static_cast<void>(message);
	static_cast<void>(mode);
	ReplyToConsole(player_controller, rule_service_.UploadItems(player_controller));
}

void ExoItemsPlugin::HandleDownloadChatCommand(
	AShooterPlayerController* player_controller,
	FString* message,
	const EChatSendMode::Type mode)
{
	static_cast<void>(message);
	static_cast<void>(mode);
	ReplyToConsole(player_controller, rule_service_.DownloadItems(player_controller));
}

void ExoItemsPlugin::HandleReloadRconCommand(RCONClientConnection* rcon_connection, RCONPacket* packet)
{
	ReplyToRcon(rcon_connection, packet, rule_service_.ReloadConfig());
}

void ExoItemsPlugin::HandleValidateConsoleCommand(APlayerController* player_controller, FString* command)
{
	static_cast<void>(command);
	ReplyToConsole(player_controller, rule_service_.ValidateConfig());
}

void ExoItemsPlugin::HandleValidateRconCommand(RCONClientConnection* rcon_connection, RCONPacket* packet)
{
	ReplyToRcon(rcon_connection, packet, rule_service_.ValidateConfig());
}

void ExoItemsPlugin::HandleListConsoleCommand(APlayerController* player_controller, FString* command)
{
	const auto arguments = ParseCommandArguments(command);
	std::string filter;
	int page = 1;

	if (arguments.size() > 2)
	{
		ReplyToConsole(player_controller, BuildListUsageReply());
		return;
	}

	if (arguments.size() == 1)
	{
		if (!TryParsePositivePage(arguments[0], page))
		{
			filter = arguments[0];
		}
	}
	else if (arguments.size() == 2)
	{
		filter = arguments[0];
		if (!TryParsePositivePage(arguments[1], page))
		{
			ReplyToConsole(player_controller, BuildListUsageReply());
			return;
		}
	}

	ReplyToConsole(player_controller, rule_service_.ListRules(filter, page));
}

void ExoItemsPlugin::HandleListRconCommand(RCONClientConnection* rcon_connection, RCONPacket* packet)
{
	const auto arguments = ParseCommandArguments(&packet->Body);
	std::string filter;
	int page = 1;

	if (arguments.size() > 2)
	{
		ReplyToRcon(rcon_connection, packet, BuildListUsageReply());
		return;
	}

	if (arguments.size() == 1)
	{
		if (!TryParsePositivePage(arguments[0], page))
		{
			filter = arguments[0];
		}
	}
	else if (arguments.size() == 2)
	{
		filter = arguments[0];
		if (!TryParsePositivePage(arguments[1], page))
		{
			ReplyToRcon(rcon_connection, packet, BuildListUsageReply());
			return;
		}
	}

	ReplyToRcon(rcon_connection, packet, rule_service_.ListRules(filter, page));
}

void ExoItemsPlugin::HandleResolveConsoleCommand(APlayerController* player_controller, FString* command)
{
	const auto arguments = ParseCommandArguments(command);
	if (arguments.size() != 1)
	{
		ReplyToConsole(player_controller, BuildResolveUsageReply());
		return;
	}

	ReplyToConsole(player_controller, rule_service_.ResolveBlueprint(arguments[0]));
}

void ExoItemsPlugin::HandleResolveRconCommand(RCONClientConnection* rcon_connection, RCONPacket* packet)
{
	const auto arguments = ParseCommandArguments(&packet->Body);
	if (arguments.size() != 1)
	{
		ReplyToRcon(rcon_connection, packet, BuildResolveUsageReply());
		return;
	}

	ReplyToRcon(rcon_connection, packet, rule_service_.ResolveBlueprint(arguments[0]));
}

void ExoItemsPlugin::HandleExplainConsoleCommand(APlayerController* player_controller, FString* command)
{
	const auto arguments = ParseCommandArguments(command);
	if (arguments.empty() || arguments.size() > 2)
	{
		ReplyToConsole(player_controller, BuildExplainUsageReply());
		return;
	}

	std::optional<uint64_t> steam_id;
	if (arguments.size() == 2)
	{
		steam_id = ExoItems::PermissionService::ParseSteamId(arguments[1]);
		if (!steam_id.has_value())
		{
			ReplyToConsole(player_controller, BuildExplainUsageReply());
			return;
		}
	}
	else
	{
		steam_id = ExoItems::PermissionService::GetSteamId(static_cast<AShooterPlayerController*>(player_controller));
	}

	ReplyToConsole(player_controller, rule_service_.ExplainBlueprint(arguments[0], steam_id));
}

void ExoItemsPlugin::HandleExplainRconCommand(RCONClientConnection* rcon_connection, RCONPacket* packet)
{
	const auto arguments = ParseCommandArguments(&packet->Body);
	if (arguments.empty() || arguments.size() > 2)
	{
		ReplyToRcon(rcon_connection, packet, BuildExplainUsageReply());
		return;
	}

	std::optional<uint64_t> steam_id;
	if (arguments.size() == 2)
	{
		steam_id = ExoItems::PermissionService::ParseSteamId(arguments[1]);
		if (!steam_id.has_value())
		{
			ReplyToRcon(rcon_connection, packet, BuildExplainUsageReply());
			return;
		}
	}

	ReplyToRcon(rcon_connection, packet, rule_service_.ExplainBlueprint(arguments[0], steam_id));
}

void ExoItemsPlugin::HandleGroupsConsoleCommand(APlayerController* player_controller, FString* command)
{
	const auto arguments = ParseCommandArguments(command);
	if (arguments.size() != 1)
	{
		ReplyToConsole(player_controller, BuildGroupsUsageReply());
		return;
	}

	const auto steam_id = ExoItems::PermissionService::ParseSteamId(arguments[0]);
	if (!steam_id.has_value())
	{
		ReplyToConsole(player_controller, BuildGroupsUsageReply());
		return;
	}

	ReplyToConsole(player_controller, rule_service_.DescribeGroups(*steam_id));
}

void ExoItemsPlugin::HandleGroupsRconCommand(RCONClientConnection* rcon_connection, RCONPacket* packet)
{
	const auto arguments = ParseCommandArguments(&packet->Body);
	if (arguments.size() != 1)
	{
		ReplyToRcon(rcon_connection, packet, BuildGroupsUsageReply());
		return;
	}

	const auto steam_id = ExoItems::PermissionService::ParseSteamId(arguments[0]);
	if (!steam_id.has_value())
	{
		ReplyToRcon(rcon_connection, packet, BuildGroupsUsageReply());
		return;
	}

	ReplyToRcon(rcon_connection, packet, rule_service_.DescribeGroups(*steam_id));
}

void ExoItemsPlugin::HandlePendingUploadsConsoleCommand(APlayerController* player_controller, FString* command)
{
	const auto arguments = ParseCommandArguments(command);
	if (arguments.size() != 1)
	{
		ReplyToConsole(player_controller, BuildPendingUploadsUsageReply());
		return;
	}

	const auto steam_id = ExoItems::PermissionService::ParseSteamId(arguments[0]);
	if (!steam_id.has_value())
	{
		ReplyToConsole(player_controller, BuildPendingUploadsUsageReply());
		return;
	}

	ReplyToConsole(player_controller, rule_service_.DescribePendingUploads(*steam_id));
}

void ExoItemsPlugin::HandlePendingUploadsRconCommand(RCONClientConnection* rcon_connection, RCONPacket* packet)
{
	const auto arguments = ParseCommandArguments(&packet->Body);
	if (arguments.size() != 1)
	{
		ReplyToRcon(rcon_connection, packet, BuildPendingUploadsUsageReply());
		return;
	}

	const auto steam_id = ExoItems::PermissionService::ParseSteamId(arguments[0]);
	if (!steam_id.has_value())
	{
		ReplyToRcon(rcon_connection, packet, BuildPendingUploadsUsageReply());
		return;
	}

	ReplyToRcon(rcon_connection, packet, rule_service_.DescribePendingUploads(*steam_id));
}

void ExoItemsPlugin::RegisterCommands()
{
	ArkApi::GetCommands().AddChatCommand(kUploadChatCommand, [](AShooterPlayerController* player_controller, FString* message, EChatSendMode::Type mode)
	{
		ExoItemsPlugin::Get().HandleUploadChatCommand(player_controller, message, mode);
	});

	ArkApi::GetCommands().AddChatCommand(kDownloadChatCommand, [](AShooterPlayerController* player_controller, FString* message, EChatSendMode::Type mode)
	{
		ExoItemsPlugin::Get().HandleDownloadChatCommand(player_controller, message, mode);
	});

	ArkApi::GetCommands().AddConsoleCommand(kReloadCommandName, [](APlayerController* player_controller, FString* command, bool)
	{
		ExoItemsPlugin::Get().HandleReloadConsoleCommand(player_controller, command);
	});

	ArkApi::GetCommands().AddRconCommand(kReloadCommandName, [](RCONClientConnection* rcon_connection, RCONPacket* packet, UWorld*)
	{
		ExoItemsPlugin::Get().HandleReloadRconCommand(rcon_connection, packet);
	});

	ArkApi::GetCommands().AddConsoleCommand(kValidateCommandName, [](APlayerController* player_controller, FString* command, bool)
	{
		ExoItemsPlugin::Get().HandleValidateConsoleCommand(player_controller, command);
	});

	ArkApi::GetCommands().AddRconCommand(kValidateCommandName, [](RCONClientConnection* rcon_connection, RCONPacket* packet, UWorld*)
	{
		ExoItemsPlugin::Get().HandleValidateRconCommand(rcon_connection, packet);
	});

	ArkApi::GetCommands().AddConsoleCommand(kListCommandName, [](APlayerController* player_controller, FString* command, bool)
	{
		ExoItemsPlugin::Get().HandleListConsoleCommand(player_controller, command);
	});

	ArkApi::GetCommands().AddRconCommand(kListCommandName, [](RCONClientConnection* rcon_connection, RCONPacket* packet, UWorld*)
	{
		ExoItemsPlugin::Get().HandleListRconCommand(rcon_connection, packet);
	});

	ArkApi::GetCommands().AddConsoleCommand(kResolveCommandName, [](APlayerController* player_controller, FString* command, bool)
	{
		ExoItemsPlugin::Get().HandleResolveConsoleCommand(player_controller, command);
	});

	ArkApi::GetCommands().AddRconCommand(kResolveCommandName, [](RCONClientConnection* rcon_connection, RCONPacket* packet, UWorld*)
	{
		ExoItemsPlugin::Get().HandleResolveRconCommand(rcon_connection, packet);
	});

	ArkApi::GetCommands().AddConsoleCommand(kExplainCommandName, [](APlayerController* player_controller, FString* command, bool)
	{
		ExoItemsPlugin::Get().HandleExplainConsoleCommand(player_controller, command);
	});

	ArkApi::GetCommands().AddRconCommand(kExplainCommandName, [](RCONClientConnection* rcon_connection, RCONPacket* packet, UWorld*)
	{
		ExoItemsPlugin::Get().HandleExplainRconCommand(rcon_connection, packet);
	});

	ArkApi::GetCommands().AddConsoleCommand(kGroupsCommandName, [](APlayerController* player_controller, FString* command, bool)
	{
		ExoItemsPlugin::Get().HandleGroupsConsoleCommand(player_controller, command);
	});

	ArkApi::GetCommands().AddRconCommand(kGroupsCommandName, [](RCONClientConnection* rcon_connection, RCONPacket* packet, UWorld*)
	{
		ExoItemsPlugin::Get().HandleGroupsRconCommand(rcon_connection, packet);
	});

	ArkApi::GetCommands().AddConsoleCommand(kPendingUploadsCommandName, [](APlayerController* player_controller, FString* command, bool)
	{
		ExoItemsPlugin::Get().HandlePendingUploadsConsoleCommand(player_controller, command);
	});

	ArkApi::GetCommands().AddRconCommand(kPendingUploadsCommandName, [](RCONClientConnection* rcon_connection, RCONPacket* packet, UWorld*)
	{
		ExoItemsPlugin::Get().HandlePendingUploadsRconCommand(rcon_connection, packet);
	});
}

void ExoItemsPlugin::UnregisterCommands()
{
	ArkApi::GetCommands().RemoveChatCommand(kUploadChatCommand);
	ArkApi::GetCommands().RemoveChatCommand(kDownloadChatCommand);
	ArkApi::GetCommands().RemoveConsoleCommand(kReloadCommandName);
	ArkApi::GetCommands().RemoveRconCommand(kReloadCommandName);
	ArkApi::GetCommands().RemoveConsoleCommand(kValidateCommandName);
	ArkApi::GetCommands().RemoveRconCommand(kValidateCommandName);
	ArkApi::GetCommands().RemoveConsoleCommand(kListCommandName);
	ArkApi::GetCommands().RemoveRconCommand(kListCommandName);
	ArkApi::GetCommands().RemoveConsoleCommand(kResolveCommandName);
	ArkApi::GetCommands().RemoveRconCommand(kResolveCommandName);
	ArkApi::GetCommands().RemoveConsoleCommand(kExplainCommandName);
	ArkApi::GetCommands().RemoveRconCommand(kExplainCommandName);
	ArkApi::GetCommands().RemoveConsoleCommand(kGroupsCommandName);
	ArkApi::GetCommands().RemoveRconCommand(kGroupsCommandName);
	ArkApi::GetCommands().RemoveConsoleCommand(kPendingUploadsCommandName);
	ArkApi::GetCommands().RemoveRconCommand(kPendingUploadsCommandName);
}

void ExoItemsPlugin::RegisterHooks()
{
	RegisterHookIfAvailable("UPrimalInventoryComponent.GetItemWeightMultiplier", &Hook_UPrimalInventoryComponent_GetItemWeightMultiplier, &UPrimalInventoryComponent_GetItemWeightMultiplier_original);
	RegisterHookIfAvailable("UPrimalInventoryComponent.NotifyItemAdded", &Hook_UPrimalInventoryComponent_NotifyItemAdded, &UPrimalInventoryComponent_NotifyItemAdded_original);
	RegisterHookIfAvailable("UPrimalInventoryComponent.AllowAddInventoryItem", &Hook_UPrimalInventoryComponent_AllowAddInventoryItem, &UPrimalInventoryComponent_AllowAddInventoryItem_original);
	RegisterHookIfAvailable("UPrimalInventoryComponent.RemoteInventoryAllowAddItems", &Hook_UPrimalInventoryComponent_RemoteInventoryAllowAddItems, &UPrimalInventoryComponent_RemoteInventoryAllowAddItems_original);
	RegisterHookIfAvailable("UPrimalItem.AllowUseInInventory", &Hook_UPrimalItem_AllowUseInInventory, &UPrimalItem_AllowUseInInventory_original);
	RegisterHookIfAvailable("UPrimalItem.CanCraft", &Hook_UPrimalItem_CanCraft, &UPrimalItem_CanCraft_original);
	RegisterHookIfAvailable("UPrimalItem.FinishCraftingBlueprint", &Hook_UPrimalItem_FinishCraftingBlueprint, &UPrimalItem_FinishCraftingBlueprint_original);
	RegisterHookIfAvailable("UPrimalItem.GetItemDescription", &Hook_UPrimalItem_GetItemDescription, &UPrimalItem_GetItemDescription_original);
	RegisterHookIfAvailable("AShooterPlayerController.ServerAddItemToArkInventory", &Hook_AShooterPlayerController_ServerAddItemToArkInventory, &AShooterPlayerController_ServerAddItemToArkInventory_original);
	RegisterHookIfAvailable("AShooterPlayerState.ServerRequestApplyEngramPoints", &Hook_AShooterPlayerState_ServerRequestApplyEngramPoints, &AShooterPlayerState_ServerRequestApplyEngramPoints_original);
	RegisterHookIfAvailable("AShooterPlayerState.AddEngramBlueprintToPlayerInventory", &Hook_AShooterPlayerState_AddEngramBlueprintToPlayerInventory, &AShooterPlayerState_AddEngramBlueprintToPlayerInventory_original);
}

void ExoItemsPlugin::UnregisterHooks()
{
	ArkApi::GetHooks().DisableHook("UPrimalInventoryComponent.GetItemWeightMultiplier", &Hook_UPrimalInventoryComponent_GetItemWeightMultiplier);
	ArkApi::GetHooks().DisableHook("UPrimalInventoryComponent.NotifyItemAdded", &Hook_UPrimalInventoryComponent_NotifyItemAdded);
	ArkApi::GetHooks().DisableHook("UPrimalInventoryComponent.AllowAddInventoryItem", &Hook_UPrimalInventoryComponent_AllowAddInventoryItem);
	ArkApi::GetHooks().DisableHook("UPrimalInventoryComponent.RemoteInventoryAllowAddItems", &Hook_UPrimalInventoryComponent_RemoteInventoryAllowAddItems);
	ArkApi::GetHooks().DisableHook("UPrimalItem.AllowUseInInventory", &Hook_UPrimalItem_AllowUseInInventory);
	ArkApi::GetHooks().DisableHook("UPrimalItem.CanCraft", &Hook_UPrimalItem_CanCraft);
	ArkApi::GetHooks().DisableHook("UPrimalItem.FinishCraftingBlueprint", &Hook_UPrimalItem_FinishCraftingBlueprint);
	ArkApi::GetHooks().DisableHook("UPrimalItem.GetItemDescription", &Hook_UPrimalItem_GetItemDescription);
	ArkApi::GetHooks().DisableHook("AShooterPlayerController.ServerAddItemToArkInventory", &Hook_AShooterPlayerController_ServerAddItemToArkInventory);
	ArkApi::GetHooks().DisableHook("AShooterPlayerState.ServerRequestApplyEngramPoints", &Hook_AShooterPlayerState_ServerRequestApplyEngramPoints);
	ArkApi::GetHooks().DisableHook("AShooterPlayerState.AddEngramBlueprintToPlayerInventory", &Hook_AShooterPlayerState_AddEngramBlueprintToPlayerInventory);
}

void ExoItemsPlugin::ReplyToConsole(APlayerController* player_controller, const FString& reply) const
{
	auto* shooter_controller = static_cast<AShooterPlayerController*>(player_controller);
	if (shooter_controller != nullptr)
	{
		FString message(reply);
		shooter_controller->ClientServerChatDirectMessage(&message, FColorList::Green, false);
	}

	Log::GetLog()->info("{}", reply.ToString());
}

void ExoItemsPlugin::ReplyToRcon(
	RCONClientConnection* rcon_connection,
	RCONPacket* packet,
	const FString& reply) const
{
	if (rcon_connection != nullptr && packet != nullptr)
	{
		FString message(reply);
		rcon_connection->SendMessageW(packet->Id, 0, &message);
	}

	Log::GetLog()->info("{}", reply.ToString());
}
} // namespace ExoItems

extern "C" __declspec(dllexport) void Plugin_Init()
{
	Log::Get().Init(kPluginName);

	try
	{
		ExoItems::ExoItemsPlugin::Get().Load();
	}
	catch (const std::exception& exception)
	{
		Log::GetLog()->error("Failed to initialize {}: {}", kPluginName, exception.what());
	}
}

extern "C" __declspec(dllexport) void Plugin_Unload()
{
	try
	{
		ExoItems::ExoItemsPlugin::Get().Unload();
	}
	catch (const std::exception& exception)
	{
		Log::GetLog()->error("Failed to unload {} cleanly: {}", kPluginName, exception.what());
	}
}
