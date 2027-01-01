use std::{env, time::Duration};

use anyhow::{Context, Result, bail};
use serde::{Deserialize, Serialize};

#[derive(Serialize)]
struct ChatRequest<'a> {
    model: &'a str,
    messages: Vec<Message>,
}

#[derive(Serialize, Deserialize)]
struct Message {
    role: String,
    content: String,
}

#[derive(Deserialize)]
struct ChatResponse {
    choices: Vec<Choice>,
}

#[derive(Deserialize)]
struct Choice {
    message: Message,
}

#[tokio::main]
async fn main() -> Result<()> {
    let prompt = env::args().skip(1).collect::<Vec<_>>().join(" ");
    if prompt.trim().is_empty() {
        bail!("usage: kurod <prompt>");
    }

    // Local Ollama by default; point these elsewhere to bring your own key.
    let base_url =
        env::var("KUROD_BASE_URL").unwrap_or_else(|_| "http://localhost:11434/v1".into());
    let model = env::var("KUROD_MODEL").unwrap_or_else(|_| "llama3.2".into());
    let api_key = env::var("KUROD_API_KEY").ok().filter(|k| !k.is_empty());

    let reply = ask(&base_url, &model, api_key.as_deref(), prompt).await?;
    println!("{reply}");
    Ok(())
}

async fn ask(base_url: &str, model: &str, api_key: Option<&str>, prompt: String) -> Result<String> {
    let client = reqwest::Client::builder()
        .connect_timeout(Duration::from_secs(10))
        .timeout(Duration::from_secs(300)) // local models can be slow to load (you obv don't have a fucking server pc)
        .build()?;

    let body = ChatRequest {
        model,
        messages: vec![Message {
            role: "user".into(),
            content: prompt,
        }],
    };

    let url = format!("{}/chat/completions", base_url.trim_end_matches('/'));
    let mut request = client.post(&url).json(&body);
    if let Some(key) = api_key {
        request = request.bearer_auth(key);
    }

    let response = request
        .send()
        .await
        .with_context(|| format!("could not reach {url}"))?;

    let status = response.status();
    let text = response.text().await?;
    if !status.is_success() {
        bail!("API returned {status}: {text}");
    }

    let parsed: ChatResponse =
        serde_json::from_str(&text).with_context(|| format!("unexpected response: {text}"))?;

    parsed
        .choices
        .into_iter()
        .next()
        .map(|c| c.message.content)
        .context("response had no choices")
}
