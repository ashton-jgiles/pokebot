import { StrictMode } from "react";
import { createRoot } from "react-dom/client";
import { App } from "./App";
import { connect, type Engine } from "../protocol/protocol";
import "../styles/index.css";

const root = document.getElementById("root");
if (root === null) {
    throw new Error("index.html has no #root element");
}

let engine: Engine | null = null;
let problem = "";
try {
    engine = connect(window);
} catch (reason) {
    problem = reason instanceof Error ? reason.message : String(reason);
}

createRoot(root).render(
    <StrictMode>{engine !== null ? <App engine={engine} /> : <p className="p-8 text-red-700">{problem}</p>}</StrictMode>,
);
