#pragma once

#include <filesystem>

#include <API/ARK/Ark.h>

#include "ItemRuleService.h"

namespace ExoItems
{
class ExoItemsPlugin
{
public:
	static ExoItemsPlugin& Get();

	void Load();
	void Unload();

	float ModifyItemWeight(UPrimalItem* item, float base_multiplier) const;
	void OnItemAdded(UPrimalItem* item);
	bool AllowInventoryAdd(UPrimalInventoryComponent* inventory, UPrimalItem* item, AShooterPlayerController* initiator) const;
	bool AllowRemoteAdd(UPrimalInventoryComponent* inventory, UPrimalItem* item, AShooterPlayerController* initiator) const;
	bool AllowUseInInventory(UPrimalItem* item, AShooterPlayerController* initiator) const;
	bool AllowArkTributeUpload(AShooterPlayerController* player_controller, UPrimalInventoryComponent* inventory, FItemNetID item_id) const;
	bool AllowEngramUnlock(AShooterPlayerState* player_state, TSubclassOf<UPrimalItem> item_class) const;
	bool AllowEngramInventoryAddition(AShooterPlayerState* player_state, TSubclassOf<UPrimalItem> item_class) const;
	bool CanCraft(UPrimalItem* item);
	void OnCraftFinished(UPrimalItem* item, int previous_remaining);
	void AppendCraftInfo(UPrimalItem* item, FString* description) const;

	void HandleReloadConsoleCommand(APlayerController* player_controller, FString* command);
	void HandleReloadRconCommand(RCONClientConnection* rcon_connection, RCONPacket* packet);
	void HandleUploadChatCommand(AShooterPlayerController* player_controller, FString* message, EChatSendMode::Type mode);
	void HandleDownloadChatCommand(AShooterPlayerController* player_controller, FString* message, EChatSendMode::Type mode);
	void HandleValidateConsoleCommand(APlayerController* player_controller, FString* command);
	void HandleValidateRconCommand(RCONClientConnection* rcon_connection, RCONPacket* packet);
	void HandleListConsoleCommand(APlayerController* player_controller, FString* command);
	void HandleListRconCommand(RCONClientConnection* rcon_connection, RCONPacket* packet);
	void HandleResolveConsoleCommand(APlayerController* player_controller, FString* command);
	void HandleResolveRconCommand(RCONClientConnection* rcon_connection, RCONPacket* packet);
	void HandleExplainConsoleCommand(APlayerController* player_controller, FString* command);
	void HandleExplainRconCommand(RCONClientConnection* rcon_connection, RCONPacket* packet);
	void HandleGroupsConsoleCommand(APlayerController* player_controller, FString* command);
	void HandleGroupsRconCommand(RCONClientConnection* rcon_connection, RCONPacket* packet);
	void HandlePendingUploadsConsoleCommand(APlayerController* player_controller, FString* command);
	void HandlePendingUploadsRconCommand(RCONClientConnection* rcon_connection, RCONPacket* packet);

private:
	ExoItemsPlugin();

	void RegisterCommands();
	void UnregisterCommands();
	void RegisterHooks();
	void UnregisterHooks();

	void ReplyToConsole(APlayerController* player_controller, const FString& reply) const;
	void ReplyToRcon(RCONClientConnection* rcon_connection, RCONPacket* packet, const FString& reply) const;

private:
	ItemRuleService rule_service_;
	bool loaded_ = false;
};
} // namespace ExoItems
