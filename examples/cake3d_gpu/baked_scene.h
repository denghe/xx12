#pragma once

// The baker and the uploader must traverse the resources in the same order.
template<class Scene, class Visit>
void ForEachProp(Scene& scene, Visit visit) {
    visit(scene.plate);
    visit(scene.caramel);
    visit(scene.spoon);
    visit(scene.leaves);
    visit(scene.berries);
    visit(scene.calyx);
    visit(scene.sugar);
    visit(scene.gold);
    visit(scene.desk);
    visit(scene.linen);
    visit(scene.sky);
    visit(scene.needles);
    visit(scene.branches);
    visit(scene.holly);
    visit(scene.bulbs);
    visit(scene.glows);
}

// Append one world-space box per consecutive index range. The generator already
// emits nearby sprigs and berry clusters together, so no index sorting is needed.
template<class Scene, class Visit>
void ForEachChunkedProp(Scene& scene, Visit visit) {
    visit(scene.needles, 2048u * 3);
    visit(scene.branches, 512u * 3);
    visit(scene.holly, 864u * 3);
    visit(scene.bulbs, 384u * 3);
}
