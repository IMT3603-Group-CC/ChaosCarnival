#pragma once

#include "CoreMinimal.h"
#include "HAL/Runnable.h"
#include <atomic>

class FInternetAddr;
class FRunnableThread;
class FSocket;
class ISocketSubsystem;

/**
 * Carries an online game's traffic between the online server's relay and this machine's listen server, on its own
 * thread.
 *
 * Players connect to the relay, not to this machine, so nobody has to open ports on their router. This tunnel keeps a
 * UDP connection open to the relay (an outbound one, which home routers allow). The relay sends each player's packets
 * down it, tagged with the player's client id. For each player the tunnel opens a local socket and passes their
 * packets to the listen server on this machine, so to the game every player looks like a connection from 127.0.0.1.
 * Replies go back the same way.
 *
 * The frames match the server's internal/protocol package in the ChaosCarnival-Server repository.
 */
class CHAOSCARNIVAL_API FRelayHostTunnel : public FRunnable
{
public:
	/**
	 * @param InRelayHost The online server's host name or address
	 * @param InTunnelPort The relay's tunnel port, from the server's reply when hosting
	 * @param InHostToken The session's host token, from the same reply
	 */
	FRelayHostTunnel(const FString& InRelayHost, int32 InTunnelPort, const FString& InHostToken);
	virtual ~FRelayHostTunnel() override;

	/** Starts the tunnel's thread. It looks up the relay's address, then registers and starts relaying. */
	bool Start();

	/** Stops the thread and closes every socket. Waits for the thread to finish. */
	void Shutdown();

	/**
	 * Sets the port this machine's listen server is on. Packets from players are dropped until it is set.
	 *
	 * @param Port The listen server's UDP port, usually 7777
	 */
	void SetListenPort(int32 Port) { ListenPort.store(Port); }

	/** True once the relay has accepted the tunnel. */
	bool IsRegistered() const { return bRegistered.load(); }

	/** True if the relay said the session no longer exists, for example because the server restarted. The tunnel stops. */
	bool WasRejected() const { return bRejected.load(); }

	/** True if the relay's address could not be found or the tunnel's socket could not be made. The tunnel stops. */
	bool HasFailed() const { return bFailed.load(); }

	// FRunnable
	virtual uint32 Run() override;
	virtual void Stop() override { bStopping.store(true); }

private:
	/** A player connected through the relay, and the local socket that stands in for them. */
	struct FClient
	{
		FSocket* Socket = nullptr;
		double LastActive = 0.0;
	};

	bool ResolveRelay();
	FSocket* MakeSocket(const TCHAR* Description, const FInternetAddr& BindAddress) const;
	void DestroySocket(FSocket*& Socket) const;

	void SendRegister();

	/** Reads every frame the relay has sent. Returns true if there were any. */
	bool ReceiveFromRelay();

	/** Reads every packet the listen server has sent to players, and sends them to the relay. Returns true if there were any. */
	bool ReceiveFromListenServer();

	void HandleRelayFrame(const uint8* Data, int32 Size);
	FClient* FindOrAddClient(uint32 ClientId);
	void RemoveClient(uint32 ClientId);

	/** Closes local sockets of players who have been quiet for a long time, in case the relay's goodbye was lost. */
	void RemoveIdleClients(double Now);

	const FString RelayHost;
	const int32 TunnelPort;
	const FString HostToken;

	ISocketSubsystem* SocketSubsystem = nullptr;
	TSharedPtr<FInternetAddr> RelayAddress;
	TSharedPtr<FInternetAddr> ListenAddress;
	FSocket* TunnelSocket = nullptr;

	/** Only touched by the tunnel's thread. */
	TMap<uint32, FClient> Clients;

	FRunnableThread* Thread = nullptr;

	std::atomic<int32> ListenPort{0};
	std::atomic<bool> bStopping{false};
	std::atomic<bool> bRegistered{false};
	std::atomic<bool> bRejected{false};
	std::atomic<bool> bFailed{false};
};
