# SPSC contract, memory model, and object lifetime

## Ownership model

The producer is the only writer of `producer_.head` and `producer_.cached_tail`. The consumer is the only writer of `consumer_.tail` and `consumer_.cached_head`. The remote index is read atomically by the opposite endpoint only when its cached view says the ring may be full or empty.

The design reserves one slot. `head == tail` means empty; `increment(head) == tail` means full. The physical capacity must be a power of two, allowing wraparound with `index & (Capacity - 1)`.

## Publication: producer to consumer

1. The producer constructs `T` in the slot at `head`.
2. It stores the next head with `memory_order_release`.
3. The consumer loads head with `memory_order_acquire` when it needs a fresh view.
4. If the consumer observes the published head, the acquire load synchronizes with the release store. The construction sequenced before publication happens-before the consumer's access to the element.

The producer's own head load is relaxed because only the producer writes that index.

## Reclamation: consumer to producer

1. The consumer moves the element to the caller's output object.
2. It destroys the object in the slot.
3. It stores the advanced tail with `memory_order_release`.
4. Before reusing a slot based on a fresh tail value, the producer loads tail with `memory_order_acquire`.

This second release/acquire pair ensures that the consumer's completed use and destruction of the old object happen-before the producer constructs a new object in that slot.

## Cached indices

The cached remote index is endpoint-local and non-atomic. It is refreshed only on the full/empty boundary path. Correctness still comes from the atomic acquire/release exchange; caching only avoids some remote atomic loads.

## Cache-line separation

Producer-owned state and consumer-owned state are distinct `alignas(64)` structures. Their sizes are rounded to a multiple of the assumed destructive-interference size, so the structures do not share the same 64-byte-aligned block. The constant is configurable in source and must be revisited for unusual hardware.

This prevents false sharing between the two endpoint state blocks under the stated alignment assumption. It does not guarantee that payload slots never share cache lines; the producer and consumer necessarily communicate through payload data.

## Object lifetime and exceptions

The queue allocates raw storage for `Capacity` elements using `std::allocator<T>`. It constructs only a slot that is known to be free, and publishes the updated head only after construction succeeds. A failed constructor therefore leaves the queue indices unchanged.

On pop, the output assignment happens before the slot is destroyed and before tail is advanced. If assignment throws, tail is not advanced and the element remains alive in the slot. A throwing move assignment can still modify its source before throwing, so the stored value is not guaranteed to be unchanged. The class requires a non-throwing destructor because the queue destructor is `noexcept`.

The queue destructor walks the remaining live range and destroys those objects. This is valid only after both endpoint threads have stopped. Concurrent destruction is outside the contract.

## Progress guarantee

Each queue endpoint performs a fixed number of queue-side atomic operations and has no internal spin/CAS retry loop. This is a bounded algorithmic path, but the C++ standard does not promise that every implementation's `std::atomic<std::size_t>` is lock-free. `is_lock_free()` reports the implementation's answer for the two index atomics. Construction, assignment, and destruction code supplied by `T` can have arbitrary behavior and is not covered by the queue's progress claim.
