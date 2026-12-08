#include "windowcaption.hpp"

#include <stdexcept>

#include <components/settings/values.hpp>

namespace Gui
{

    WindowCaption::WindowCaption()
        : mLeft(nullptr)
        , mRight(nullptr)
        , mClient(nullptr)
    {
    }

    void WindowCaption::initialiseOverride()
    {
        Base::initialiseOverride();

        assignWidget(mLeft, "Left");
        assignWidget(mRight, "Right");

        assignWidget(mClient, "Client");
        assignWidget(mEmblem, "Emblem");
        if (!mClient)
            throw std::runtime_error("WindowCaption needs an EditBox Client widget in its skin");
    }

    void WindowCaption::setCaption(const MyGUI::UString& value)
    {
        EditBox::setCaption(value);
        align();
    }

    void WindowCaption::setSize(const MyGUI::IntSize& value)
    {
        Base::setSize(value);
        align();
    }

    void WindowCaption::setCoord(const MyGUI::IntCoord& value)
    {
        Base::setCoord(value);
        align();
    }

    void WindowCaption::align()
    {
        MyGUI::IntSize textSize = getTextSize();
        MyGUI::Widget* caption = mClient;
        caption->setSize(textSize.width + 24, caption->getHeight());

        int barwidth = (getWidth() - caption->getWidth()) / 2;
        caption->setPosition(barwidth, caption->getTop());
        int leftWidth = barwidth;
        if (mEmblem)
        {
            // Just before the text (the client pads it by 12), the left bar stopping short of it.
            const bool room = barwidth >= mEmblem->getWidth() + 8 && Settings::jediwind().mInterfaceTheme.get();
            mEmblem->setVisible(room && textSize.width > 0);
            if (mEmblem->getVisible())
            {
                const int x = barwidth + 10 - mEmblem->getWidth();
                mEmblem->setPosition(x, mEmblem->getTop());
                leftWidth = x - 2;
            }
        }
        if (mLeft)
            mLeft->setCoord(0, mLeft->getTop(), leftWidth, mLeft->getHeight());
        if (mRight)
            mRight->setCoord(barwidth + caption->getWidth(), mRight->getTop(), barwidth, mRight->getHeight());
    }

}
