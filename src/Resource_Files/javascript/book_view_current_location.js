(() => {
    let node = window.getSelection().anchorNode;
    if (!node) return "";

    const path = [node.nodeName + " -1"];
    while (node.parentElement) {
        const parent = node.parentElement;
        // Only the final text node uses a childNodes index. Every other
        // step must ignore whitespace and comments between elements.
        const siblings = node.nodeType === Node.TEXT_NODE ? parent.childNodes : parent.children;
        const index = Array.prototype.indexOf.call(siblings, node);
        if (index < 0) return "";
        path.push(parent.tagName + " " + index);
        node = parent;
    }
    return node === document.documentElement ? path.reverse().join(",") : "";
})()
