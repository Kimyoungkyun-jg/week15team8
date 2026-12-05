function Tick(deltaTime)
    if IsLobbyEveryoneReady() then
        StartLobbyGame("Main")
    end
end
