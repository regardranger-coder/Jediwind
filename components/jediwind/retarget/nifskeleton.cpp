#include "nifskeleton.hpp"

#include <components/nif/node.hpp>

namespace Jediwind::Retarget
{
    namespace
    {
        void collect(const Nif::NiAVObject& node, int parent, Skeleton& out)
        {
            const auto* group = dynamic_cast<const Nif::NiNode*>(&node);
            if (!group)
                return;
            const int index = static_cast<int>(out.mNames.size());
            out.mNames.push_back(node.mName);
            out.mParents.push_back(parent);
            out.mBindLocal.push_back(Matrix3x4::fromOsg(node.mTransform.toMatrix()));
            for (const auto& child : group->mChildren)
                if (!child.empty())
                    collect(*child.getPtr(), index, out);
        }
    }

    Skeleton skeletonFromNif(const Nif::NiAVObject& root)
    {
        Skeleton skeleton;
        collect(root, -1, skeleton);
        skeleton.computeModelSpace();
        return skeleton;
    }
}
