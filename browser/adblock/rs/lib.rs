// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

//! Bridge between Elvind's C++ code and the adblock-rust engine (ADR 9).

use std::collections::HashSet;

use adblock::cosmetic_filter_cache::ProceduralOrActionFilter;
use adblock::lists::ParseOptions;
use adblock::request::Request;
use adblock::resources::{PermissionMask, Resource};
use adblock::url_parser::ResolvesDomain;
use adblock::{Engine as AdblockEngine, FilterSet};

#[cxx::bridge(namespace = "elvind::adblock::ffi")]
mod ffi {
    /// What the engine decided for one network request.
    struct CheckResult {
        /// The request should not be loaded.
        block: bool,
        /// A rule matched but an exception rule allows the request.
        exception: bool,
        /// With `block`: a `data:` URL to answer with instead of an error
        /// (`$redirect` rules), or empty.
        redirect: String,
    }

    /// Cosmetic resources for one page.
    struct CosmeticResources {
        /// CSS selectors to hide on this page.
        hide_selectors: Vec<String>,
        /// CSS rules to add to this page as they are (`:style(...)` rules).
        style_rules: Vec<String>,
        /// Class and id selectors exempt from generic hiding, passed back to
        /// `hidden_class_id_selectors`.
        exceptions: Vec<String>,
        /// The page asked not to apply generic hiding rules.
        generichide: bool,
        /// JavaScript of the `+js(...)` scriptlets for this page, to run in
        /// the page's main world before its own scripts; or empty.
        injected_script: String,
    }

    unsafe extern "C++" {
        include!("elvind/adblock/domain_resolver.h");

        /// The registrable domain (eTLD+1) of `host`, or an empty string.
        #[cxx_name = "GetRegistrableDomain"]
        fn get_registrable_domain(host: &str) -> String;
    }

    extern "Rust" {
        type Engine;

        /// Installs Chromium's public suffix list as the engine's domain
        /// resolver. Call once, before any other function.
        fn init_domain_resolver();

        /// Builds an engine from filter lists in Adblock Plus syntax.
        /// `trusted[i]` is 1 if list `i` may use trusted scriptlets (the
        /// lists of uBlock Origin itself). `hide_only[i]` is 1 if the
        /// scriptlets of list `i` are left out: it can only hide and block.
        fn engine_from_lists(
            lists: &Vec<String>,
            trusted: &Vec<u8>,
            hide_only: &Vec<u8>,
        ) -> Box<Engine>;

        /// Loads an engine saved with `serialize`. Returns false if the data
        /// is from another version or damaged.
        fn engine_from_serialized(data: &[u8], out: &mut Box<Engine>) -> bool;

        /// An engine with no rules.
        fn empty_engine() -> Box<Engine>;

        fn serialize(self: &Engine) -> Vec<u8>;

        /// Gives the engine its scriptlets and redirect resources, a JSON
        /// list in adblock-rust's format. Returns false if it does not parse.
        fn use_resources(self: &mut Engine, json: &str) -> bool;

        /// `request_type` uses the names of the filter syntax: "script",
        /// "image", "stylesheet", "xmlhttprequest", "sub_frame"…
        fn check(self: &Engine, url: &str, source_url: &str, request_type: &str) -> CheckResult;

        fn cosmetic_resources(self: &Engine, url: &str) -> CosmeticResources;

        fn hidden_class_id_selectors(
            self: &Engine,
            classes: &Vec<String>,
            ids: &Vec<String>,
            exceptions: &Vec<String>,
        ) -> Vec<String>;

        /// The generic rules of `lists` that hide one class or one id
        /// (`##.name`, `###name`) on every page, as selectors. `lists`: what
        /// the engine was built from.
        fn plain_generic_selectors(self: &Engine, lists: &Vec<String>) -> Vec<String>;
    }
}

pub struct Engine {
    engine: AdblockEngine,
}

struct ChromiumResolver;

impl ResolvesDomain for ChromiumResolver {
    fn get_host_domain(&self, host: &str) -> (usize, usize) {
        let domain = ffi::get_registrable_domain(host);
        if domain.is_empty() || !host.ends_with(domain.as_str()) {
            return (0, host.len());
        }
        (host.len() - domain.len(), host.len())
    }
}

fn init_domain_resolver() {
    // A second call keeps the first resolver, which is the same one.
    let _ = adblock::url_parser::set_domain_resolver(Box::new(ChromiumResolver));
}

/// The rules of `list` without its scriptlets (`##+js(...)`).
fn without_scriptlets(list: &str) -> String {
    list.lines().filter(|line| !line.contains("#+js(")).collect::<Vec<_>>().join("\n")
}

/// The rules of `list` without the scriptlets that press a button of a consent
/// notice: some are in lists that are not about cookies (bbc.com).
fn without_consent_clicks(list: &str) -> String {
    list.lines()
        .filter(|line| {
            !(line.contains("#+js(trusted-click-element")
                && line.to_ascii_lowercase().contains("consent"))
        })
        .collect::<Vec<_>>()
        .join("\n")
}

/// The CSS rule of a `:style(...)` rule, given as the engine's JSON; `None`
/// for the rules that need more than CSS, which Elvind does not apply.
fn style_rule(action: &str) -> Option<String> {
    let (selector, style) =
        serde_json::from_str::<ProceduralOrActionFilter>(action).ok()?.as_css()?;
    // The rule must stay one rule, and never load anything.
    let unsafe_style = style.contains(['{', '}', '\\', '@'])
        || style.contains("/*")
        || style.to_ascii_lowercase().contains("url(")
        || style.to_ascii_lowercase().contains("image-set(");
    if unsafe_style || selector.contains(['{', '}']) {
        return None;
    }
    Some(format!("{selector}{{{style}}}"))
}

/// Whether `name` needs no escaping in a selector. Others are rare.
fn is_plain_name(name: &str) -> bool {
    name.starts_with(|c: char| c.is_ascii_alphabetic() || c == '_')
        && name.chars().all(|c| c.is_ascii_alphanumeric() || c == '-' || c == '_')
}

fn engine_from_lists(
    lists: &Vec<String>,
    trusted: &Vec<u8>,
    hide_only: &Vec<u8>,
) -> Box<Engine> {
    let mut filter_set = FilterSet::new(false);
    for (i, list) in lists.iter().enumerate() {
        let mut options = ParseOptions::default();
        if trusted.get(i).copied().unwrap_or(0) != 0 {
            options.permissions = PermissionMask::from_bits(1);
        }
        let list = if hide_only.get(i).copied().unwrap_or(0) != 0 {
            without_scriptlets(list)
        } else {
            without_consent_clicks(list)
        };
        filter_set.add_filter_list(list, options);
    }
    Box::new(Engine { engine: AdblockEngine::new_with_filter_set(filter_set) })
}

fn engine_from_serialized(data: &[u8], out: &mut Box<Engine>) -> bool {
    let mut engine = AdblockEngine::default();
    if engine.deserialize(data).is_err() {
        return false;
    }
    *out = Box::new(Engine { engine });
    true
}

fn empty_engine() -> Box<Engine> {
    Box::new(Engine { engine: AdblockEngine::default() })
}

impl Engine {
    fn serialize(&self) -> Vec<u8> {
        self.engine.serialize()
    }

    fn use_resources(&mut self, json: &str) -> bool {
        match serde_json::from_str::<Vec<Resource>>(json) {
            Ok(resources) => {
                self.engine.use_resources(resources);
                true
            }
            Err(_) => false,
        }
    }

    fn check(&self, url: &str, source_url: &str, request_type: &str) -> ffi::CheckResult {
        let request = match Request::new(url, source_url, request_type, "get") {
            Ok(request) => request,
            Err(_) => {
                return ffi::CheckResult { block: false, exception: false, redirect: String::new() }
            }
        };
        let result = self.engine.check_network_request(&request);
        let block = result.should_block();
        ffi::CheckResult {
            block,
            exception: result.exception.is_some(),
            redirect: if block { result.redirect.unwrap_or_default() } else { String::new() },
        }
    }

    fn cosmetic_resources(&self, url: &str) -> ffi::CosmeticResources {
        let resources = self.engine.url_cosmetic_resources(url);
        ffi::CosmeticResources {
            hide_selectors: resources.hide_selectors.into_iter().collect(),
            style_rules: resources
                .procedural_actions
                .iter()
                .filter_map(|action| style_rule(action))
                .collect(),
            exceptions: resources.exceptions.into_iter().collect(),
            generichide: resources.generichide,
            injected_script: resources.injected_script,
        }
    }

    fn hidden_class_id_selectors(
        &self,
        classes: &Vec<String>,
        ids: &Vec<String>,
        exceptions: &Vec<String>,
    ) -> Vec<String> {
        let exceptions: HashSet<String> = exceptions.iter().cloned().collect();
        self.engine.hidden_class_id_selectors(classes, ids, &exceptions)
    }

    fn plain_generic_selectors(&self, lists: &Vec<String>) -> Vec<String> {
        let mut classes = HashSet::new();
        let mut ids = HashSet::new();
        for line in lists.iter().flat_map(|list| list.lines()) {
            let Some(selector) = line.trim().strip_prefix("##") else { continue };
            if let Some(name) = selector.strip_prefix('.').filter(|name| is_plain_name(name)) {
                classes.insert(name);
            } else if let Some(name) = selector.strip_prefix('#').filter(|name| is_plain_name(name))
            {
                ids.insert(name);
            }
        }
        // The engine has the last word, as in the look at the whole page. It
        // also gives the longer rules that start with a name: left out.
        self.engine
            .hidden_class_id_selectors(&classes, &ids, &HashSet::new())
            .into_iter()
            .filter(|selector| {
                selector.strip_prefix('.').is_some_and(|name| classes.contains(name))
                    || selector.strip_prefix('#').is_some_and(|name| ids.contains(name))
            })
            .collect()
    }
}
