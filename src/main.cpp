#include <Geode/Geode.hpp>
#include <Geode/modify/CCSprite.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/GameObject.hpp>
#include <Geode/modify/EndLevelLayer.hpp>

#define isEnabled Mod::get()->getSettingValue<bool>
#define getFrameByName CCSpriteFrameCache::get()->spriteFrameByName

using namespace geode::prelude;

/*
    Code adapted from Rated Layouts mod, with ArcticWoof's approval:
    https://github.com/RatedLayouts/RatedLayouts/blob/main/src/hook/GameObjectCoin.cpp

    The code is re-used (and optimized) in MyPlayLayer::updateCoins() function and CCSprite and GameObject hooks
*/

class $modify(CCSprite) {
    void setDisplayFrame(CCSpriteFrame* newFrame) {
        if (this->getID() == "blue-coin"_spr) {
            bool isRobtop = PlayLayer::get()->m_level->m_levelType == GJLevelType::Main;
            std::string coinType = isRobtop ? "Secret" : "User";

            if (!newFrame) {
                newFrame = getFrameByName(isRobtop ? "SecretCoin1.png"_spr : "UserCoin1.png"_spr);
                CCSprite::setDisplayFrame(newFrame);
                return;
            }
            
            for (int i = 1; i <= 4; i++) {
                std::string coinName = fmt::format("{}Coin{}.png"_spr, coinType, i);
                auto coinFrame = getFrameByName(coinName.c_str());

                if (coinFrame && coinFrame->getTexture() == newFrame->getTexture()) {
                    CCSprite::setDisplayFrame(newFrame);
                    break;
                }
            }
        } else CCSprite::setDisplayFrame(newFrame);
    }
};

class $modify(MyPlayLayer, PlayLayer) {
    struct Fields {
        std::array<bool, 3> m_coinPicks = {};
        std::vector<GameObject*> m_coinArr;
    };

    bool hasCoin(int n) {
        if (m_level->m_levelType == GJLevelType::Editor) {
            switch (n) {
                case 1: return m_level->m_firstCoinVerified;
                case 2: return m_level->m_secondCoinVerified;
                case 3: return m_level->m_thirdCoinVerified;
            }
        }

        auto coinKey = m_level->getCoinKey(n);
        auto statsMng = GameStatsManager::sharedState();
        if (!coinKey || !statsMng) return false;

        if (m_level->m_levelType == GJLevelType::Main) return statsMng->hasSecretCoin(coinKey);
        return statsMng->hasUserCoin(coinKey) || statsMng->hasPendingUserCoin(coinKey);
    }

    void updateCoins() {
        std::string coinType = m_level->m_levelType == GJLevelType::Main ? "Secret" : "User";
        int coinCount = m_fields->m_coinArr.size();

        for (int i = 0; i < coinCount; i++) {
            if (this->hasCoin(i + 1)) {
                auto coinSpr = typeinfo_cast<CCSprite*>(m_fields->m_coinArr[i]);
                
                if (!coinSpr) continue;
                coinSpr->stopAllActions();

                auto coinAnim = CCAnimation::create();
                CCSpriteFrame* firstFrame = nullptr;

                for (int j = 1; j <= 4; j++) {
                    std::string coinName = fmt::format("{}Coin{}.png"_spr, coinType, j);
                    if (auto coinFrame = getFrameByName(coinName.c_str())) {
                        if (!firstFrame) firstFrame = coinFrame;
                        coinAnim->addSpriteFrame(coinFrame);
                    }
                }

                if (coinAnim->getFrames() && coinAnim->getFrames()->count() > 0) {
                    coinAnim->setDelayPerUnit(0.1f);
                    if (firstFrame) coinSpr->setDisplayFrame(firstFrame);
                    coinSpr->runAction(CCRepeatForever::create(CCAnimate::create(coinAnim)));

                    coinSpr->setColor({ 255, 255, 255 });
                    coinSpr->setID("blue-coin"_spr);
                }
            }
        }
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        m_fields->m_coinPicks = {};
    }

    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();
        if (!isEnabled("mod-enable")) return;

        for (auto* gameObj : CCArrayExt<GameObject*>(this->m_objects)) {
            if (gameObj->m_objectID == 142 || gameObj->m_objectID == 1329) {
                m_fields->m_coinArr.push_back(gameObj);
                gameObj->m_addToNodeContainer = true;
            }
        }

        std::sort(m_fields->m_coinArr.begin(), m_fields->m_coinArr.end(),
            [](GameObject* coinOne, GameObject* coinTwo) {
                auto effectOne = typeinfo_cast<EffectGameObject*>(coinOne);
                auto effectTwo = typeinfo_cast<EffectGameObject*>(coinTwo);
                return effectOne->m_secretCoinID < effectTwo->m_secretCoinID;
            }
        );
        
        this->updateCoins();
    }
};

class $modify(PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        if (isEnabled("pause-menu")) {
            auto playLayer = static_cast<MyPlayLayer*>(PlayLayer::get());
            if (playLayer->m_level->m_levelType == GJLevelType::Editor) return;

            auto bottomMenu = m_mainLayer->getChildByID("bottom-button-menu");
            if (!bottomMenu) return;

            auto coinMenu = bottomMenu->getChildByID("coin-container");
            if (!coinMenu) return;

            if (playLayer->m_level->m_coins == 0 || coinMenu->getChildrenCount() == 0) return;

            bool isRobtop = playLayer->m_level->m_levelType == GJLevelType::Main;
            std::string frameName = isRobtop ? "SecretCoinT.png"_spr : "UserCoinT.png"_spr;
            auto blueFrame = CCSprite::createWithSpriteFrameName(frameName.c_str());

            auto coinFrame = blueFrame->displayFrame();
            if (!coinFrame) return;

            for (int i = 0; i < coinMenu->getChildrenCount(); i++) {
                if (playLayer->hasCoin(i + 1) && playLayer->m_fields->m_coinPicks[i]) {
                    auto coinID = fmt::format("coin-{}", i + 1);
                    auto coinObj = coinMenu->getChildByID(coinID);
                    auto coinSpr = typeinfo_cast<CCSprite*>(coinObj);
                    if (coinSpr) coinSpr->setDisplayFrame(coinFrame);
                }
            }

            coinMenu->updateLayout();
        }
    }
};

class $modify(GameObject) {
    void playDestroyObjectAnim(GJBaseGameLayer* gameLayer) {
        if (m_objectID == 142 || m_objectID == 1329) {
            if (gameLayer->m_isEditor || !this->isVisible() || !isEnabled("mod-enable")) {
                GameObject::playDestroyObjectAnim(gameLayer);
                return;
            }

            auto playLayer = static_cast<MyPlayLayer*>(PlayLayer::get());
            size_t coinCount = playLayer->m_fields->m_coinArr.size();
            int coinIndex = -1;

            for (size_t i = 0; i < coinCount; i++) {
                if (playLayer->m_fields->m_coinArr[i] == this) {
                    playLayer->m_fields->m_coinPicks[i] = true;
                    coinIndex = static_cast<int>(i + 1);
                }
            }

            if (coinIndex == -1) coinIndex = 1;
            CCNode* parentNode = this->getParent();
            std::vector<CCNode*> prevChildren;

            for (auto childNode : parentNode->getChildrenExt()) {
                prevChildren.push_back(childNode);
            }

            GameObject::playDestroyObjectAnim(gameLayer);
            if (!playLayer->hasCoin(coinIndex)) return;

            for (auto childNode : parentNode->getChildrenExt()) {
                bool hasExisted = false;
                for (auto& n : prevChildren) {
                    if (n == childNode) {
                        hasExisted = true;
                        break;
                    }
                }

                if (hasExisted) continue;

                if (auto coinSpr = typeinfo_cast<CCSprite*>(childNode)) {
                    CCAnimation* coinAnim = CCAnimation::create();
                    CCSpriteFrame* firstFrame = nullptr;
                    std::string coinType = this->m_objectID == 142 ? "Secret" : "User";

                    for (int i = 1; i <= 4; i++) {
                        auto coinName = fmt::format("{}Coin{}.png"_spr, coinType, i);
                        if (auto coinFrame = getFrameByName(coinName.c_str())) {
                            if (!firstFrame) firstFrame = coinFrame;
                            coinAnim->addSpriteFrame(coinFrame);
                        }
                    }

                    if (coinAnim->getFrames() && coinAnim->getFrames()->count() > 0) {
                        coinAnim->setDelayPerUnit(0.05f);
                        if (firstFrame) coinSpr->setDisplayFrame(firstFrame);
                        coinSpr->runAction(CCRepeatForever::create(CCAnimate::create(coinAnim)));

                        coinSpr->setColor({ 255, 255, 255 });
                        coinSpr->setID("blue-coin"_spr);
                    }
                }
            }

            return;
        }

        GameObject::playDestroyObjectAnim(gameLayer);
    }
};

class $modify(EndLevelLayer) {
	void customSetup() {
		EndLevelLayer::customSetup();
        if (!isEnabled("mod-enable")) return;

        auto playLayer = static_cast<MyPlayLayer*>(PlayLayer::get());
        auto isRobtop = playLayer->m_level->m_levelType == GJLevelType::Main;

		auto mainLayer = this->getChildByID("main-layer");
        if (isEnabled("restart-fix")) playLayer->updateCoins();
        const char* frameName = isRobtop ? "SecretCoin1.png"_spr : "UserCoin1.png"_spr;

		for (int i = 1; i <= 3; i++) {
            if (!playLayer->m_fields->m_coinPicks[i-1]) continue;
			auto coinNode = fmt::format("coin-{}-sprite", i);
			auto blueNode = fmt::format("blue-coin-{}"_spr, i);
			
            if (auto oldSpr = typeinfo_cast<CCSprite*>(mainLayer->getChildByID(coinNode))) {
                auto newSpr = CCSprite::createWithSpriteFrameName(frameName);
                newSpr->setPosition(oldSpr->getPosition());
                oldSpr->setColor({ 255, 255, 255 });

                mainLayer->addChild(newSpr, 10);
                newSpr->setID(blueNode);
            }
		}
	}
};