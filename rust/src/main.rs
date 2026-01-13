#![allow(dead_code)]
use std::time::{Duration, Instant};
use std::task::{Context, Poll};

enum MyFuture {
    Step0,
    Step1(Instant),
    Step2(Instant),
}

impl Future for MyFuture {
    type Output = i32;
    fn poll(mut self: std::pin::Pin<&mut Self>, _cx: &mut Context<'_>) -> Poll<Self::Output> {
        use MyFuture::*;
        match *self {
            Step0 => {
                println!("Going to step 1!");
                *self = Step1(Instant::now());
            },
            Step1(started) => {
                if started.elapsed() > Duration::from_secs(2) {
                    println!("Going to step 2!");
                    *self = Step2(Instant::now());
                }
            }
            Step2(started) => {
                if started.elapsed() > Duration::from_secs(1) {
                    println!("Done");
                    return Poll::Ready(42);
                }
            }
        }
        // _cx.waker().wake_by_ref();
        Poll::Pending
    }
}

fn manually_call() {
    let waker = futures::task::noop_waker();
    let mut cx = Context::from_waker(&waker);
    let future = MyFuture::Step0;
    let mut future = std::pin::pin!(future);
    loop {
        if let Poll::Ready(v) = future.as_mut().poll(&mut cx) {
            println!("{v}");
            break;
        }
    }
}

fn tokio_my_future() {
    let rt = tokio::runtime::Runtime::new().unwrap();
    let future = MyFuture::Step0;
    let v = rt.block_on(future);
    println!("{v}");
}

async fn my_async_fn() -> i32 {
    println!("Going to step 1!");
    tokio::time::sleep(Duration::from_secs(2)).await;
    println!("Going to step 2!");
    tokio::time::sleep(Duration::from_secs(1)).await;
    println!("Done");
    42
}

fn tokio_my_async_fn() {
    let rt = tokio::runtime::Runtime::new().unwrap();
    let future = my_async_fn();
    let v = rt.block_on(future);
    println!("{v}");
}

#[tokio::main]
async fn tokio_derive() {
    let future = my_async_fn();
    let v = future.await;
    println!("{v}");
}

fn main() {
    // manually_call();
    // tokio_my_future();
    // tokio_my_async_fn();
    tokio_derive();
}
