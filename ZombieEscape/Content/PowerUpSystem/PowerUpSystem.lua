local WIDGET_PATH = "Content/PowerUpSystem/PowerUpSystem.widget"
local ACQUISITION_WIDGET_PATH = "Content/PowerUpSystem/PowerUpAcquisition.widget"
local REROLL_WIDGET_PATH = "Content/PowerUpSystem/PowerUpReroll.widget"
local LIST_WIDGET_PATH = "Content/PowerUpSystem/PowerUpList.widget"
local LIST_ENTRY_COUNT = 21
local LIST_CATEGORIES = { "enhancement", "soul_sync" }   -- 카테고리 색 이름 텍스트를 하나씩 둔다
local APPEAR_SOUND_PATH = "Sounds/Augment/augment_appear.wav"
local REROLL_SOUND_PATH = "Sounds/Augment/augment_refresh.wav"
local SELECT_SOUND_PATH = "Sounds/Augment/augment_select_silver.wav"
local CATALOG_PATH = "Content/PowerUpSystem/PowerUpCatalog.lua"
local ICON_PATH = "Content/PowerUpSystem/Icons/"
local CARD_COUNT = 3
local POP_DURATION = 0.38
local FAN_DURATION = 0.25
local TURN_DURATION = 0.44
local TITLE_LETTER_DURATION = 0.20
local TITLE_LETTER_DELAY = 0.046
local SOUL_SYNC_CATEGORY = "soul_sync"
local SOUL_BURST_DURATION = 0.16
local SOUL_WAVE_DURATION = 0.54
local KICK_DURATION = 0.34
local TOSS_DURATION = 0.32
local LANDING_HOLD = 0.075
local RETURN_DURATION = 0.44
local IMPACT_DURATION = 0.11
local REROLL_SHAKE_SCALE = 0.4
local REROLL_SHAKE_DURATION = 0.15
local DISMISS_DURATION = 0.48
local ACQUIRE_DURATION = 0.64
local VIGNETTE_FADE_IN_DURATION = 0.32
local VIGNETTE_FADE_OUT_START = 0.19
local POP_FRAMES = 28
local FAN_FRAMES = 22
local TURN_FRAMES = 32
local TURN_REVEAL_FRAMES = 9
local TITLE_LETTER_COUNT = 7
local TITLE_LETTER_FRAMES = 16
local SOUL_BURST_FRAMES = 12
local SOUL_WAVE_FRAMES = 36
local KICK_FRAMES = 24
local TOSS_FRAMES = 30
local RETURN_FRAMES = 32
local SCREEN_FLASH_FRAMES = 5
local LANDING_VARIANTS = 13 -- -30 to +30 degrees in five-degree steps.
local DROP_FRAMES = 24
local ACQUIRE_FRAMES = 40
local VIGNETTE_FADE_FRAMES = 32
local DESCRIPTION_LINES = 5
local OFFER_SLOTS = { { 2 }, { 1, 3 }, { 1, 2, 3 } }
-- Design coordinates from the Cards panel and its button offsets in the widget.
local CARD_LAYOUT = {
    designHeight = 1080,
    rowWidthFraction = 0.8,
    rowHeight = 980,
    rowOffsetY = 24,
    cardTop = 116,
    cardWidthFraction = 0.32,
    cardStrideFraction = 0.34,
    selectTop = 574,
    selectWidth = 224,
    selectHeight = 64,
    refreshTop = 754,
    refreshWidth = 270,
    refreshHeight = 90,
}

local cards = {}
local badges = {}
local iconScreens = {}
local nameLabels = {}
local definitionsById = {}
local ownedInOrder = {}
local modal
local isOpen = false
local canRefresh = false
local pawnId, revision, offerId = 0, 0, 0
local pendingAction
local cancelButton
local introElapsed
local introCenter
local hoveredCard
local title
local backdrop
local acquisition
local activeRerolls = 0
local rerollFlash
local rerollShakeElapsed

local function requireWidget(screen, name)
    local widget = screen:Find(name)
    assert(widget, "PowerUpSystem widget is missing " .. name)
    return widget
end

local function loadCatalog()
    local readCatalog, message = loadfile(CATALOG_PATH, "t", {})
    assert(readCatalog, message)
    local catalog = readCatalog()
    assert(type(catalog) == "table" and type(catalog.categories) == "table" and type(catalog.powerUps) == "table",
        "Invalid PowerUpCatalog")

    for id, category in pairs(catalog.categories) do
        assert(type(category.name) == "string" and category.name ~= "", "Missing category name: " .. id)
        assert(category.ownership == "exclusive" or category.ownership == "multiple", "Invalid ownership: " .. id)
        assert(type(category.badgeBackground) == "string" and type(category.identityColor) == "string",
            "Missing category appearance: " .. id)
    end
    local ids = {}
    for _, definition in ipairs(catalog.powerUps) do
        local id = definition.id
        assert(type(id) == "string" and id:match("^[a-zA-Z0-9_%-]+$") and not ids[id], "Invalid or duplicate power-up ID")
        ids[id] = true
        local category = catalog.categories[definition.category]
        assert(category, "Unknown category: " .. id)
        assert(type(definition.name) == "string" and definition.name ~= "", "Missing name: " .. id)
        assert(type(definition.icon) == "string" and definition.icon:match("^[a-zA-Z0-9_%-]+$"), "Invalid icon name: " .. id)
        assert(type(definition.description) == "string", "Missing description: " .. id)
        assert(type(definition.stats) == "table", "Missing stats table: " .. id)
        for _, entry in ipairs(definition.stats) do
            assert(type(entry.stat) == "string" and entry.stat ~= "", "Missing stat name: " .. id)
            assert(entry.operation == "add" or entry.operation == "multiply" or entry.operation == "set", "Invalid operation: " .. id)
            assert(entry.value == nil or type(entry.value) == "number", "Invalid stat value: " .. id)
        end
        definition.categoryName = category.name
        assert(type(definition.lines) == "table" and #definition.lines <= DESCRIPTION_LINES,
            "Rebuild the power-up catalog for: " .. id)
    end
    return catalog.powerUps
end

local function findFrames(screen, prefix, count)
    local frames = {}
    for index = 1, count do
        frames[index] = requireWidget(screen, prefix .. index)
    end
    return frames
end

local function setName(screen, prefix, definition)
    local label = requireWidget(screen, prefix .. "Name_" .. definition.category)
    local previous = nameLabels[prefix]
    if previous and previous ~= label then
        previous.Visible = false
    end
    label:SetText(definition.name)
    label.Visible = true
    nameLabels[prefix] = label
end

local function setDescription(screen, prefix, lines)
    for index = 1, DESCRIPTION_LINES do
        requireWidget(screen, prefix .. "Description" .. index):SetText(lines[index] or "")
    end
end

local function prepareTransitionFrames(screen, frames, definition)
    for _, frame in ipairs(frames) do
        local category = screen:Find(frame.Name .. "Category")
        if category then
            category:SetText(definition.categoryName)
            setName(screen, frame.Name, definition)
        end
        if screen:Find(frame.Name .. "Description1") then
            setDescription(screen, frame.Name, definition.lines)
        end
    end
end

local function iconScreen(definition)
    local screen = iconScreens[definition.icon]
    if not screen then
        local path = ICON_PATH .. definition.icon .. ".widget"
        screen = assert(CreateWidget(path), "Missing power-up icon widget: " .. path)
        iconScreens[definition.icon] = screen
        screen:AddToViewport(52)
		if script_state.screen then
			screen.Visible = script_state.screen.Visible
		end
    end
    return screen
end

local function setFrame(animation, frame)
    if animation.frame == frame then
        return
    end
    if animation.frame then
        animation.frame.Visible = false
    end
    animation.frame = frame
    if frame then
        frame.Visible = true
    end
end

local function setVignetteFade(fraction)
    local eased = fraction * fraction * (3 - 2 * fraction)
    local index = math.floor(eased * #backdrop.fade + 0.5)
    setFrame(backdrop, index == 0 and backdrop.original or backdrop.fade[index])
end

local function updateBadges(pending)
    for index, badge in ipairs(badges) do
        local definition = ownedInOrder[index]
        if definition and definition ~= pending then
            local prefix = "Badge" .. index
            setFrame(badge.background, requireWidget(script_state.screen, prefix .. "Frame_" .. definition.category))
            setFrame(badge.icon, requireWidget(iconScreen(definition), prefix .. "Icon"))
        else
            setFrame(badge.background, nil)
            setFrame(badge.icon, nil)
        end
    end
end

local function frameIndex(count, elapsed, duration)
    return math.min(count, math.floor(elapsed / duration * count) + 1)
end

local function frameAt(frames, elapsed, duration)
    return frames[frameIndex(#frames, elapsed, duration)]
end

local function setTitleTime(elapsed)
    title.panel.Visible = elapsed ~= nil
    for index, letter in ipairs(title.letters) do
        local age = elapsed and elapsed - (index - 1) * TITLE_LETTER_DELAY
        setFrame(letter, age and age >= 0 and frameAt(letter.frames, age, TITLE_LETTER_DURATION) or nil)
    end
    local endTime = TITLE_LETTER_DURATION + (#title.letters - 1) * TITLE_LETTER_DELAY
    title.elapsed = elapsed and elapsed < endTime and elapsed or nil
end

local function setSoulEffect(effect, elapsed)
    local frame
    if elapsed then
        if elapsed < SOUL_BURST_DURATION then
            frame = frameAt(effect.burst, elapsed, SOUL_BURST_DURATION)
        else
            local waveElapsed = (elapsed - SOUL_BURST_DURATION) % SOUL_WAVE_DURATION
            frame = frameAt(effect.wave, waveElapsed, SOUL_WAVE_DURATION)
            elapsed = SOUL_BURST_DURATION + waveElapsed
        end
    end
    effect.elapsed = elapsed
    setFrame(effect, frame)
end

local function prepareCard(card)
    card.front.Visible = false
    card.refresh.Visible = false
    card.refreshUsed.Visible = card.refreshed
    setFrame(card.icon, nil)
    local definition = card.definition
    card.categoryLabel:SetText(definition.categoryName)
    setName(script_state.screen, card.prefix, definition)
    setDescription(script_state.screen, card.prefix, definition.lines)
end

local function revealCard(card)
    setFrame(card, nil)
    setFrame(card.reveal, nil)
    card.front.Visible = true
    setFrame(card.icon, requireWidget(iconScreen(card.definition), card.prefix .. "Icon"))
    card.refresh.Visible = canRefresh and not card.refreshed
    card.refreshUsed.Visible = card.refreshed
    if card.definition.category == SOUL_SYNC_CATEGORY then
        setSoulEffect(card.soulEffect, 0)
    end
end

local function tickIntro(dt)
    introElapsed = introElapsed + dt
    if introElapsed < POP_DURATION then
        local fadeIn = math.min(1, introElapsed / VIGNETTE_FADE_IN_DURATION)
        setVignetteFade(1 - fadeIn)
        setFrame(introCenter, frameAt(introCenter.pop, introElapsed, POP_DURATION))
        return
    end
    setFrame(backdrop, backdrop.original)

    local hasSides = cards[1].definition ~= nil or cards[3].definition ~= nil
    local elapsed = introElapsed - POP_DURATION
    if hasSides and elapsed < FAN_DURATION then
        setFrame(introCenter, cards[2].definition and introCenter.pop[#introCenter.pop] or nil)
        for slot = 1, 3, 2 do
            local card = cards[slot]
            if card.definition then
                setFrame(card, frameAt(card.fan, elapsed, FAN_DURATION))
            end
        end
        return
    end

    setFrame(introCenter, nil)
    local turnElapsed = elapsed - (hasSides and FAN_DURATION or 0)
    if turnElapsed < TURN_DURATION then
        local index = frameIndex(TURN_FRAMES, turnElapsed, TURN_DURATION)
        local revealIndex = index - (TURN_FRAMES - TURN_REVEAL_FRAMES)
        for _, card in ipairs(cards) do
            if card.definition then
                setFrame(card, card.turn[index])
                if revealIndex >= 1 then
                    setFrame(card.reveal, card.reveal.frames[revealIndex])
                    setFrame(card.icon, card.revealIcons[revealIndex])
                end
            end
        end
        return
    end

    introElapsed = nil
    for _, card in ipairs(cards) do
        if card.definition then
            revealCard(card)
        end
    end
    setTitleTime(0)
end

local function stopReroll(card)
    if not card.rerollElapsed then
        return
    end
    card.rerollElapsed = nil
    setFrame(card, nil)
    setFrame(card.flash, nil)
    if rerollFlash.card == card then
        setFrame(rerollFlash, nil)
        rerollFlash.card = nil
    end
    card.rerollPanel.Visible = false
    card.landingPanel.Visible = false
    activeRerolls = activeRerolls - 1
    if activeRerolls == 0 then
        script_state.rerollScreen:RemoveFromViewport()
    end
end

local function tickReroll(card, dt)
    if not card.rerollElapsed then
        return
    end
    card.rerollElapsed = card.rerollElapsed + dt
    local elapsed = card.rerollElapsed
    setFrame(card.flash, elapsed < IMPACT_DURATION and frameAt(card.impact, elapsed, IMPACT_DURATION) or nil)
    if rerollFlash.card == card then
        local frame = elapsed < IMPACT_DURATION and frameAt(rerollFlash.frames, elapsed, IMPACT_DURATION) or nil
        setFrame(rerollFlash, frame)
        if not frame then rerollFlash.card = nil end
    end
    local tossEnd = KICK_DURATION + TOSS_DURATION
    local turnStart = tossEnd + LANDING_HOLD
    if elapsed < KICK_DURATION then
        setFrame(card, frameAt(card.kick[card.direction], elapsed, KICK_DURATION))
    elseif elapsed < tossEnd then
        setFrame(card, frameAt(card.toss, elapsed - KICK_DURATION, TOSS_DURATION))
    elseif elapsed < turnStart then
        setFrame(card, card.toss[#card.toss])
    elseif elapsed < turnStart + RETURN_DURATION then
        setFrame(card, frameAt(card.turnAfterToss, elapsed - turnStart, RETURN_DURATION))
    else
        stopReroll(card)
        revealCard(card)
    end
end

local function stopRerollShake()
    if rerollShakeElapsed then
        rerollShakeElapsed = nil
        StopAllCameraShakes(true)
    end
end

local function closeSelection()
    introElapsed = nil
    isOpen = false
    modal.Visible = false
    cancelButton.Visible = false
    setFrame(introCenter, nil)
    setFrame(backdrop, nil)
    setTitleTime(nil)
    for _, card in ipairs(cards) do
        stopReroll(card)
        card.hover.Visible = false
        card.slot.Visible = false
        setFrame(card.icon, nil)
    end
    hoveredCard = nil
    stopRerollShake()
    SetEscapeAugmentMenuOpen(false)
end

local function openSelection(offers)
    local slots = OFFER_SLOTS[#offers]
    if not slots then return end

    for _, card in ipairs(cards) do
        card.definition = nil
        card.offer = nil
        card.rerollElapsed = nil
        card.refreshed = false
        card.slot.Visible = false
        setFrame(card, nil)
        setFrame(card.reveal, nil)
        setFrame(card.icon, nil)
        setFrame(card.flash, nil)
        setSoulEffect(card.soulEffect, nil)
    end

    for index, slot in ipairs(slots) do
        local card = cards[slot]
        card.offer = offers[index]
        card.definition = assert(definitionsById[card.offer.id], "Unknown offered augment: " .. card.offer.id)
        card.refreshed = card.offer.rerolled
        prepareCard(card)
        prepareTransitionFrames(script_state.screen, card.reveal.frames, card.definition)
        card.revealIcons = findFrames(iconScreen(card.definition), card.prefix .. "RevealIcon", TURN_REVEAL_FRAMES)
        card.slot.Visible = true
    end

    SetEscapeAugmentMenuOpen(true)
    PlaySound2D(APPEAR_SOUND_PATH, 0.7)
    setTitleTime(nil)
    modal.Visible = true
    cancelButton.Visible = true
    isOpen = true
    introElapsed = 0
end

local function refreshCard(card, offer)
    local screen = script_state.rerollScreen
    local landing = math.random(LANDING_VARIANTS)
    card.landingPanel = requireWidget(screen, card.prefix .. "Angle" .. landing)
    card.toss = findFrames(screen, card.prefix .. "Toss" .. landing .. "_", TOSS_FRAMES)
    card.turnAfterToss = findFrames(screen, card.prefix .. "Return" .. landing .. "_", RETURN_FRAMES)
    card.offer = offer
    card.definition = assert(definitionsById[offer.id], "Unknown offered augment: " .. offer.id)
    card.refreshed = true
    card.rerollElapsed = 0
    card.direction = math.random(#card.kick)
    setSoulEffect(card.soulEffect, nil)
    prepareCard(card)
    if activeRerolls == 0 then
        screen:AddToViewport(51)
    end
    activeRerolls = activeRerolls + 1
    card.rerollPanel.Visible = true
    card.landingPanel.Visible = true
    setFrame(card, card.kick[card.direction][1])
    setFrame(card.flash, card.impact[1])
    rerollFlash.card = card
    setFrame(rerollFlash, rerollFlash.frames[1])
    PlaySound2D(REROLL_SOUND_PATH, 0.7)
    stopRerollShake()
    if StartCameraShake(REROLL_SHAKE_SCALE) then
        rerollShakeElapsed = 0
    end
end

local function selectCard(card)
    local definition = card.definition
    local badgeSlot = #ownedInOrder
    local screen = script_state.acquisitionScreen
    local flightName = card.prefix .. "Acquire" .. badgeSlot .. "_"
    local flight = findFrames(screen, flightName, ACQUIRE_FRAMES)
    local selectedIcons = iconScreen(definition)
    local flightIcons = findFrames(selectedIcons, flightName .. "Icon", ACQUIRE_FRAMES)
    local flightPanel = requireWidget(screen, flightName .. "Track")
    local flightIconPanel = requireWidget(selectedIcons, flightName .. "TrackIcons")
    prepareTransitionFrames(screen, flight, definition)
    for _, offered in ipairs(cards) do
        if offered ~= card and offered.definition then
            offered.dismiss = findFrames(screen, offered.prefix .. "Drop", DROP_FRAMES)
            local dismissedIcons = iconScreen(offered.definition)
            offered.dismissIcons = findFrames(dismissedIcons, offered.prefix .. "DropIcon", DROP_FRAMES)
            offered.dismissIconPanel = requireWidget(dismissedIcons, offered.prefix .. "DropTrackIcons")
            offered.dismissPanel = requireWidget(screen, offered.prefix .. "DropTrack")
            prepareTransitionFrames(screen, offered.dismiss, offered.definition)
        end
    end

    PlaySound2D(SELECT_SOUND_PATH, 0.7)
    updateBadges(definition)
    acquisition = { elapsed = 0, card = card, flight = flight, flightIcons = flightIcons,
        flightPanel = flightPanel, flightIconPanel = flightIconPanel }

    setTitleTime(nil)
    cancelButton.Visible = false
    for _, offered in ipairs(cards) do
        offered.slot.Visible = false
        setFrame(offered.icon, nil)
        setSoulEffect(offered.soulEffect, nil)
        stopReroll(offered)
        if offered == card then
            flightPanel.Visible = true
            flightIconPanel.Visible = true
            setFrame(offered, flight[1])
            setFrame(offered.icon, flightIcons[1])
        elseif offered.definition then
            offered.dismissPanel.Visible = true
            offered.dismissIconPanel.Visible = true
            setFrame(offered, offered.dismiss[1])
            setFrame(offered.icon, offered.dismissIcons[1])
        end
    end
    screen:AddToViewport(51)
end

local function tickAcquisition(dt)
    acquisition.elapsed = acquisition.elapsed + dt
    local elapsed = acquisition.elapsed
    local selected = acquisition.card

    for _, card in ipairs(cards) do
        if card ~= selected and card.definition then
            if elapsed < DISMISS_DURATION then
                setFrame(card, frameAt(card.dismiss, elapsed, DISMISS_DURATION))
                setFrame(card.icon, frameAt(card.dismissIcons, elapsed, DISMISS_DURATION))
            else
                setFrame(card, nil)
                setFrame(card.icon, nil)
                card.dismissPanel.Visible = false
                card.dismissIconPanel.Visible = false
            end
        end
    end

    if elapsed < ACQUIRE_DURATION then
        setFrame(selected, frameAt(acquisition.flight, elapsed, ACQUIRE_DURATION))
        setFrame(selected.icon, frameAt(acquisition.flightIcons, elapsed, ACQUIRE_DURATION))
        if elapsed >= VIGNETTE_FADE_OUT_START then
            setVignetteFade((elapsed - VIGNETTE_FADE_OUT_START) / (ACQUIRE_DURATION - VIGNETTE_FADE_OUT_START))
        end
        return
    end

    setFrame(selected, nil)
    setFrame(selected.icon, nil)
    acquisition.flightPanel.Visible = false
    acquisition.flightIconPanel.Visible = false
    setFrame(backdrop, nil)
    script_state.acquisitionScreen:RemoveFromViewport()
    updateBadges()
    acquisition = nil
    closeSelection()
end

local function hitButton()
    local width, height = GetViewportSize()
    local x, y = GetMousePosition()
    if width <= 0 or height <= 0 or x < 0 or x >= width or y < 0 or y >= height then
        return
    end

    local layout = CARD_LAYOUT
    local scale = height / layout.designHeight
    local rowWidth = width * layout.rowWidthFraction
    local rowX = x - (width - rowWidth) / 2
    local cardStride = rowWidth * layout.cardStrideFraction
    local cardWidth = rowWidth * layout.cardWidthFraction
    local card = cards[math.floor(rowX / cardStride) + 1]
    local slotX = rowX % cardStride
    if not card or not card.definition or not card.front.Visible or slotX >= cardWidth then
        return
    end

    local cardX = math.abs(slotX - cardWidth / 2) / scale
    local cardY = (y - height / 2) / scale + layout.rowHeight / 2 - layout.rowOffsetY - layout.cardTop
    if cardX < layout.selectWidth / 2
        and cardY >= layout.selectTop and cardY < layout.selectTop + layout.selectHeight then
        return card, "select"
    elseif cardX < layout.refreshWidth / 2
        and cardY >= layout.refreshTop and cardY < layout.refreshTop + layout.refreshHeight then
        return card, "refresh"
    end
end

local function submitAction(action, card)
    if offerId == 0 or (pendingAction and action ~= "cancel") then return end
    pendingAction = 2.0
    local offer = card and card.offer
    SubmitEscapeAugmentAction(offerId, action, offer and offer.slot or 0, offer and offer.value or 0)
end

local function updateButtons()
    local card, button = hitButton()
    local hover = button == "select" and card or nil
    if hover ~= hoveredCard then
        if hoveredCard then
            hoveredCard.hover.Visible = false
        end
        hoveredCard = hover
        if hover then
            hover.hover.Visible = true
        end
    end

    -- The embedded viewport can lose the button release to the editor after a press.
    if card and IsLeftMouseButtonPressed() then
        if button == "select" then
            submitAction(button, card)
        elseif card.refresh.Visible then
            submitAction(button, card)
        end
    end
end

local function syncSelection()
    local state = GetEscapeAugmentState(pawnId, revision)
    if not state then return end

    if state.pawn ~= pawnId or (state.offerId ~= 0 and state.offerId ~= offerId) then
        if acquisition then tickAcquisition(ACQUIRE_DURATION) end
        if isOpen then closeSelection() end
    end
    local previousOfferId = offerId
    pawnId, revision, offerId = state.pawn, state.revision, state.offerId
    pendingAction = nil
    canRefresh = state.canReroll
    ownedInOrder = {}
    for _, id in ipairs(state.owned) do
        local definition = definitionsById[id]
        if definition then ownedInOrder[#ownedInOrder + 1] = definition end
    end

    if offerId == 0 then
        if isOpen and previousOfferId ~= 0 then
            for _, card in ipairs(cards) do
                if card.offer and card.offer.id == state.selected then
                    selectCard(card)
                    return
                end
            end
            closeSelection()
        end
        updateBadges(acquisition and acquisition.card.definition)
    elseif not isOpen then
        updateBadges()
        openSelection(state.cards)
    else
        for index, slot in ipairs(OFFER_SLOTS[#state.cards]) do
            local card, offer = cards[slot], state.cards[index]
            if card.offer.id ~= offer.id then refreshCard(card, offer) end
        end
    end
end

local function findCard(screen, rerollScreen, index)
    local prefix = "Card" .. index
    local card = {
        prefix = prefix,
        slot = requireWidget(screen, prefix),
        front = requireWidget(screen, prefix .. "Front"),
        categoryLabel = requireWidget(screen, prefix .. "Category"),
        icon = {},
        hover = requireWidget(screen, prefix .. "SelectHover"),
        refresh = requireWidget(screen, prefix .. "Refresh"),
        refreshUsed = requireWidget(screen, prefix .. "RefreshUsed"),
        turn = findFrames(screen, prefix .. "Turn", TURN_FRAMES),
        reveal = { frames = findFrames(screen, prefix .. "Reveal", TURN_REVEAL_FRAMES) },
        soulEffect = {
            burst = findFrames(screen, prefix .. "SoulBurst", SOUL_BURST_FRAMES),
            wave = findFrames(screen, prefix .. "SoulWave", SOUL_WAVE_FRAMES),
        },
        rerollPanel = requireWidget(rerollScreen, prefix .. "Reroll"),
        kick = {},
        impact = findFrames(rerollScreen, prefix .. "Impact", 3),
        flash = {},
    }
    if index ~= 2 then
        card.fan = findFrames(screen, prefix .. "Fan", FAN_FRAMES)
    end
    for direction = 1, 3 do
        card.kick[direction] = findFrames(rerollScreen, prefix .. "Kick" .. direction .. "_", KICK_FRAMES)
    end
    return card
end

-- Tab을 누르는 동안 획득한 증강을 보여 준다. 같은 증강을 여러 번 얻었으면 한 칸에 횟수로 묶는다
local augmentList = nil

local function fillAugmentList()
    local list = augmentList
    local entries, byId = {}, {}
    for _, definition in ipairs(ownedInOrder) do
        local entry = byId[definition.id]
        if entry then
            entry.count = entry.count + 1
        else
            entry = { definition = definition, count = 1 }
            byId[definition.id] = entry
            entries[#entries + 1] = entry
        end
    end
    list.title:SetText(#ownedInOrder > 0 and ("획득한 증강 " .. #ownedInOrder) or "획득한 증강")
    list.empty.Visible = #entries == 0
    for index, slot in ipairs(list.entries) do
        local entry = entries[index]
        slot.panel.Visible = entry ~= nil
        if entry then
            local definition = entry.definition
            slot.category:SetText(definition.categoryName)
            local name = entry.count > 1 and (definition.name .. " x" .. entry.count) or definition.name
            for category, label in pairs(slot.names) do
                label.Visible = category == definition.category
                label:SetText(category == definition.category and name or "")
            end
            slot.icon:SetTexture(ICON_PATH .. definition.icon .. ".png")
            for line = 1, DESCRIPTION_LINES do
                slot.lines[line]:SetText(definition.lines[line] or "")
            end
        end
    end
    local hidden = #entries - #list.entries
    list.more:SetText(hidden > 0 and ("외 " .. hidden .. "개") or "")
    list.filled = ownedInOrder
end

local function createAugmentList()
    local screen = CreateWidget(LIST_WIDGET_PATH)
    if not screen then return nil end
    local list = {
        screen = screen,
        title = requireWidget(screen, "ListTitle"),
        empty = requireWidget(screen, "ListEmpty"),
        more = requireWidget(screen, "ListMore"),
        entries = {},
    }
    for index = 1, LIST_ENTRY_COUNT do
        local prefix = "Entry" .. index
        local slot = {
            panel = requireWidget(screen, prefix),
            category = requireWidget(screen, prefix .. "Category"),
            icon = requireWidget(screen, prefix .. "Icon"),
            names = {},
            lines = {},
        }
        for _, category in ipairs(LIST_CATEGORIES) do
            slot.names[category] = requireWidget(screen, prefix .. "Name_" .. category)
        end
        for line = 1, DESCRIPTION_LINES do
            slot.lines[line] = requireWidget(screen, prefix .. "Line" .. line)
        end
        list.entries[index] = slot
    end
    screen.Visible = false
    screen:AddToViewport(45)
    return list
end

local function tickAugmentList(dead)
    local list = augmentList
    if not list then return end
    local show = not dead and not isOpen and IsEscapeAugmentListOpen()
    if show and (not list.screen.Visible or list.filled ~= ownedInOrder) then
        fillAugmentList()
    end
    if list.screen.Visible ~= show then
        list.screen.Visible = show
    end
end

function BeginPlay()
    local definitions = loadCatalog()
    for _, definition in ipairs(definitions) do definitionsById[definition.id] = definition end
    local screen = CreateWidget(WIDGET_PATH)
    if not screen then
        return
    end
    local acquisitionScreen = CreateWidget(ACQUISITION_WIDGET_PATH)
    if not acquisitionScreen then
        screen:Destroy()
        return
    end
    local rerollScreen = CreateWidget(REROLL_WIDGET_PATH)
    if not rerollScreen then
        acquisitionScreen:Destroy()
        screen:Destroy()
        return
    end
    script_state.screen = screen
    script_state.acquisitionScreen = acquisitionScreen
    script_state.rerollScreen = rerollScreen
    rerollFlash = { frames = findFrames(rerollScreen, "ScreenFlash", SCREEN_FLASH_FRAMES) }
    local selection = requireWidget(screen, "Selection")
    cancelButton = requireWidget(screen, "CancelSelection")
    cancelButton:BindClick(function() submitAction("cancel") end)
    introCenter = { pop = findFrames(screen, "IntroPop", POP_FRAMES) }
    title = { panel = requireWidget(screen, "Title"), letters = {} }
    for index = 1, TITLE_LETTER_COUNT do
        title.letters[index] = { frames = findFrames(screen, "TitleLetter" .. index .. "_", TITLE_LETTER_FRAMES) }
    end
    backdrop = {
        original = requireWidget(screen, "Backdrop"),
        fade = findFrames(screen, "BackdropFade", VIGNETTE_FADE_FRAMES),
    }

    for index = 1, CARD_COUNT do
        cards[index] = findCard(screen, rerollScreen, index)
    end
    for index = 1, #definitions do
        badges[index] = { background = {}, icon = {} }
    end
    updateBadges()
    screen:AddToViewport(50)
	if IsEscapeHudPlayerDead() then
		screen.Visible = false
		for _, icon in pairs(iconScreens) do
			icon.Visible = false
		end
	end
    modal = selection
    augmentList = createAugmentList()
end

function Tick(dt)
    if not modal then
        return
    end
    local dead = IsEscapeHudPlayerDead()
    local screen = script_state.screen
    if dead and screen.Visible then
        if acquisition then
            tickAcquisition(ACQUIRE_DURATION)
        elseif isOpen then
            closeSelection()
        end
    end
    tickAugmentList(dead)
    if screen.Visible == dead then
        screen.Visible = not dead
        for _, icon in pairs(iconScreens) do
            icon.Visible = not dead
        end
    end
    if dead then return end

    if rerollShakeElapsed then
        rerollShakeElapsed = rerollShakeElapsed + dt
        if rerollShakeElapsed >= REROLL_SHAKE_DURATION then
            stopRerollShake()
        end
    end
    syncSelection()
    if pendingAction then
        pendingAction = pendingAction - dt
        if pendingAction <= 0 then pendingAction = nil end
    end
    if offerId ~= 0 and IsKeyPressed("X") then submitAction("cancel") end
    if isOpen then
        if introElapsed then
            tickIntro(dt)
        elseif acquisition then
            tickAcquisition(dt)
        else
            if title.elapsed then
                setTitleTime(title.elapsed + dt)
            end
            for _, card in ipairs(cards) do
                local elapsed = card.soulEffect.elapsed
                if elapsed then
                    setSoulEffect(card.soulEffect, elapsed + dt)
                end
                tickReroll(card, dt)
            end
            updateButtons()
        end
    end
end

function EndPlay()
    stopRerollShake()
    if augmentList and augmentList.screen:IsValid() then
        augmentList.screen:Destroy()
    end
    augmentList = nil
    local screen = script_state.screen
    local acquisitionScreen = script_state.acquisitionScreen
    local rerollScreen = script_state.rerollScreen
    script_state.screen = nil
    script_state.acquisitionScreen = nil
    script_state.rerollScreen = nil
    modal = nil
    isOpen = false
    introElapsed = nil
    hoveredCard = nil
    acquisition = nil
    activeRerolls = 0
    title = nil
    backdrop = nil
    rerollFlash = nil
    nameLabels = {}
    badges = {}
    ownedInOrder = {}
    definitionsById = {}
    pawnId, revision, offerId = 0, 0, 0
    pendingAction = nil
    cancelButton = nil
    for _, icon in pairs(iconScreens) do
        if icon:IsValid() then icon:Destroy() end
    end
    iconScreens = {}
    if screen and screen:IsValid() then
        screen:Destroy()
    end
    if acquisitionScreen and acquisitionScreen:IsValid() then
        acquisitionScreen:Destroy()
    end
    if rerollScreen and rerollScreen:IsValid() then
        rerollScreen:Destroy()
    end
    SetEscapeAugmentMenuOpen(false)
end

function OnReload()
    EndPlay()
    BeginPlay()
end
