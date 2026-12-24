#pragma once
#include "Core/Core.h"
#include <new>
#include <utility>
#include <type_traits>
#include <limits>
#include <cstdint>

using int32 = int32_t;
using uint32 = uint32_t;

/**
 * @brief Dynamic contiguous array container modeled after Unreal Engine's TArray.
 *
 * Automatically manages raw heap memory via custom allocators, capacity growth,
 * placement-new construction, and manual element destruction.
 * @tparam ElementType Type of elements stored in the container.
 */
template<typename ElementType>
class TArray
{
private:
    ElementType* Data = nullptr;
    int32 ArrayNum = 0;
    int32 ArrayMax = 0;

    /**
     * @brief Grows the internal buffer and relocates existing elements.
     *
     * Capacity is never reduced. If allocation fails, the original buffer,
     * element count, and capacity remain unchanged.
     *
     * @param NewMax Target capacity (number of elements) for the new buffer.
     * @return true when the requested capacity is available, false on failure.
     */
    bool Reallocate(int32 NewMax)
    {
        if (NewMax <= ArrayMax) return true;
        if (NewMax <= 0) return false;

        const int32 ElementsToMove = (ArrayNum < NewMax) ? ArrayNum : NewMax;
        const size_t NewSize = static_cast<size_t>(NewMax) * sizeof(ElementType);

        if constexpr (std::is_trivially_copyable_v<ElementType>)
        {
            void* NewData = NwxReAllocHeap(Data, NewSize);
            if (NewData == nullptr) return false;

            Data = static_cast<ElementType*>(NewData);
            ArrayMax = NewMax;
            ArrayNum = ElementsToMove;
            return true;
        }
        else
        {
            ElementType* NewData = static_cast<ElementType*>(
                NwxAlocateHeap(NewSize));
            if (NewData == nullptr) return false;

            for (int32 i = 0; i < ElementsToMove; ++i)
            {
                new (&NewData[i]) ElementType(std::move(Data[i]));
                Data[i].~ElementType();
            }
            for (int32 i = ElementsToMove; i < ArrayNum; ++i)
            {
                Data[i].~ElementType();
            }
            if (Data != nullptr)
            {
                NwxFreeHeap(Data);
            }

            Data = NewData;
            ArrayMax = NewMax;
            ArrayNum = ElementsToMove;
            return true;
        }
    }

    /** Ensures that one more element can be appended without losing data. */
    bool EnsureCapacityForOneMore()
    {
        if (ArrayNum < ArrayMax) return true;
        if (ArrayMax > std::numeric_limits<int32>::max() / 2) return false;

        const int32 NewMax = (ArrayMax == 0) ? 4 : ArrayMax * 2;
        return Reallocate(NewMax);
    }

public:
    /** @brief Default constructor creating an empty array with no heap allocation. */
    TArray() = default;

    /** @brief Destructor destroying all active elements and freeing heap memory. */
    ~TArray() { empty(); }

    /**
     * @brief Copy constructor performing a deep copy of all active elements.
     * @param Other Source array to copy from.
     */
    TArray(const TArray& Other)
    {
        if (Other.ArrayNum > 0)
        {
            ArrayNum = Other.ArrayNum;
            ArrayMax = Other.ArrayNum;
            Data = static_cast<ElementType*>(NwxAlocateHeap(ArrayMax * sizeof(ElementType)));
            for (int32 i = 0; i < ArrayNum; ++i)
            {
                new (&Data[i]) ElementType(Other.Data[i]);
            }
        }
    }

    /**
     * @brief Move constructor transferring buffer ownership without heap allocations.
     * @param Other Source array to move from (left in a valid empty state).
     */
    TArray(TArray&& Other) noexcept
        : Data(Other.Data), ArrayNum(Other.ArrayNum), ArrayMax(Other.ArrayMax)
    {
        Other.Data = nullptr;
        Other.ArrayNum = 0;
        Other.ArrayMax = 0;
    }

    /**
     * @brief Copy assignment operator performing a deep copy of all active elements.
     * @param Other Source array to copy from.
     * @return Reference to this array.
     */
    TArray& operator=(const TArray& Other)
    {
        if (this != &Other)
        {
            empty();
            if (Other.ArrayNum > 0)
            {
                ArrayNum = Other.ArrayNum;
                ArrayMax = Other.ArrayNum;
                Data = static_cast<ElementType*>(NwxAlocateHeap(ArrayMax * sizeof(ElementType)));
                for (int32 i = 0; i < ArrayNum; ++i)
                {
                    new (&Data[i]) ElementType(Other.Data[i]);
                }
            }
        }
        return *this;
    }

    /**
     * @brief Move assignment operator transferring buffer ownership without heap allocations.
     * @param Other Source array to move from (left in a valid empty state).
     * @return Reference to this array.
     */
    TArray& operator=(TArray&& Other) noexcept
    {
        if (this != &Other)
        {
            empty();
            Data = Other.Data;
            ArrayNum = Other.ArrayNum;
            ArrayMax = Other.ArrayMax;

            Other.Data = nullptr;
            Other.ArrayNum = 0;
            Other.ArrayMax = 0;
        }
        return *this;
    }

    /**
     * @brief Appends a copy of an item, growing capacity only when necessary.
     * @param Item Constant reference to the element to copy into the array.
     * @return true if the element was appended, false on allocation failure.
     */
    bool add(const ElementType& Item)
    {
        if (!EnsureCapacityForOneMore()) return false;
        new (&Data[ArrayNum++]) ElementType(Item);
        return true;
    }

    /**
     * @brief Appends an item by moving it, growing capacity only when necessary.
     * @param Item Rvalue reference to the element to move into the array.
     * @return true if the element was appended, false on allocation failure.
     */
    bool add(ElementType&& Item)
    {
        if (!EnsureCapacityForOneMore()) return false;
        new (&Data[ArrayNum++]) ElementType(std::move(Item));
        return true;
    }

    /**
     * @brief Constructs a new element in-place at the end of the array.
     * @tparam ArgsType Types of constructor arguments forwarded to ElementType.
     * @param Args Arguments forwarded to construct the new element.
     * @return Index of the new element, or -1 on allocation failure.
     */
    template<typename... ArgsType>
    int32 emplace(ArgsType&&... Args)
    {
        if (!EnsureCapacityForOneMore()) return -1;
        const int32 Index = ArrayNum;
        new (&Data[ArrayNum++]) ElementType(std::forward<ArgsType>(Args)...);
        return Index;
    }

    /**
     * @brief Removes an element at the given index and shifts subsequent elements left.
     * @param Index Zero-based index of the element to remove.
     */
    void removeat(int32 Index)
    {
        if (!isvalidindex(Index)) return;
        for (int32 i = Index; i < ArrayNum - 1; ++i)
        {
            Data[i] = std::move(Data[i + 1]);
        }
        Data[ArrayNum - 1].~ElementType();
        --ArrayNum;
    }

    /**
     * @brief Removes an element at the given index in O(1) time by swapping it with the last element.
     * @note Does not preserve the relative order of elements.
     * @param Index Zero-based index of the element to remove.
     */
    void removeatswap(int32 Index)
    {
        if (!isvalidindex(Index)) return;
        if (Index != ArrayNum - 1)
        {
            Data[Index] = std::move(Data[ArrayNum - 1]);
        }
        Data[ArrayNum - 1].~ElementType();
        --ArrayNum;
    }

    /**
     * @brief Removes and destroys the last element in the array if non-empty.
     */
    void pop()
    {
        if (ArrayNum > 0)
        {
            Data[ArrayNum - 1].~ElementType();
            --ArrayNum;
        }
    }

    /**
     * @brief Destroys all elements and frees allocated heap memory.
     */
    void empty()
    {
        if (Data != nullptr)
        {
            for (int32 i = 0; i < ArrayNum; ++i)
            {
                Data[i].~ElementType();
            }
            NwxFreeHeap(Data);
            Data = nullptr;
        }
        ArrayNum = 0;
        ArrayMax = 0;
    }

    /**
     * @brief Destroys all active elements while retaining the allocated capacity.
     *
     * This is the appropriate operation for a reusable queue: its size becomes
     * zero, but ArrayMax and the heap buffer are preserved for subsequent appends.
     */
    void reset()
    {
        for (int32 i = 0; i < ArrayNum; ++i)
        {
            Data[i].~ElementType();
        }
        ArrayNum = 0;
    }

    /**
     * @brief Preallocates heap memory to hold at least the specified number of elements.
     * @param Number Minimum capacity to reserve.
     */
    void reserve(int32 Number)
    {
        if (Number > ArrayMax)
        {
            Reallocate(Number);
        }
    }

    /**
     * @brief Resizes the array to contain NewNum elements, constructing or destroying as needed.
     * @param NewNum Target number of active elements.
     */
    void setnum(int32 NewNum)
    {
        if (NewNum < 0) NewNum = 0;

        if (NewNum > ArrayNum)
        {
            if (NewNum > ArrayMax && !Reallocate(NewNum)) return;
            for (int32 i = ArrayNum; i < NewNum; ++i)
            {
                new (&Data[i]) ElementType();
            }
        }
        else if (NewNum < ArrayNum)
        {
            for (int32 i = NewNum; i < ArrayNum; ++i)
            {
                Data[i].~ElementType();
            }
        }
        ArrayNum = NewNum;
    }

    /**
     * @brief Checks if a given index is within the valid bounds of the array.
     * @param Index Zero-based index to test.
     * @return true if 0 <= Index < Num(), false otherwise.
     */
    bool isvalidindex(int32 Index) const { return Index >= 0 && Index < ArrayNum; }

    /** @return Current number of active elements in the array. */
    int32 num() const { return ArrayNum; }

    /** @return Total number of elements the currently allocated buffer can hold. */
    int32 Max() const { return ArrayMax; }

    /** @return true if the array contains no active elements, false otherwise. */
    bool isempty() const { return ArrayNum == 0; }

    /** @return Raw pointer to the underlying contiguous data buffer. */
    ElementType* getdata() { return Data; }

    /** @return Const raw pointer to the underlying contiguous data buffer. */
    const ElementType* getdata() const { return Data; }

    /**
     * @brief Accesses an element by index without bounds checking.
     * @param Index Zero-based index of the element.
     * @return Reference to the element at Index.
     */
    ElementType& operator[](int32 Index) { return Data[Index]; }

    /**
     * @brief Accesses a const element by index without bounds checking.
     * @param Index Zero-based index of the element.
     * @return Const reference to the element at Index.
     */
    const ElementType& operator[](int32 Index) const { return Data[Index]; }

    /**
     * @brief Returns a reference to an element relative to the end of the array.
     * @param IndexFromTheEnd Offset from the last element (0 returns the very last element).
     * @return Reference to the requested element.
    */
    ElementType& last(int32 IndexFromTheEnd = 0) { return Data[ArrayNum - 1 - IndexFromTheEnd]; }
    /**
     * @brief Returns a const reference to an element relative to the end of the array.
     * @param IndexFromTheEnd Offset from the last element (0 returns the very last element).
     * @return Const reference to the requested element.
    */
    const ElementType& last(int32 IndexFromTheEnd = 0) const { return Data[ArrayNum - 1 - IndexFromTheEnd]; }
    /**
     * @brief Searches for the first occurrence of an item in the array.
     * @param Item Element value to search for.
     * @return Zero-based index of the found element, or -1 if not found.
    */
    int32 find(const ElementType& Item) const{
    for (int32 i = 0; i < ArrayNum; ++i){
        if (Data[i] == Item) return i;
    }
        return -1;
    }
    /**
     * @brief Checks whether the array contains a specific element.
     * @param Item Element value to search for.
     * @return true if the element exists in the array, false otherwise.
    */
    bool contains(const ElementType& Item) const{
        return find(Item) != -1;
    }
    /** @return Pointer to the first element (for range-based for loops). */
    ElementType* begin() { return Data; }
    /** @return Pointer past the last active element (for range-based for loops). */
    ElementType* end() { return Data + ArrayNum; }
    /** @return Const pointer to the first element (for range-based for loops). */
    const ElementType* begin() const { return Data; }
    /** @return Const pointer past the last active element (for range-based for loops). */
    const ElementType* end() const { return Data + ArrayNum; }
};

template<typename ElementType>
class RingArray
{
private:
    ElementType* data = nullptr;
    uint32_t capacity = 0;
    uint32_t head = 0;
    uint32_t tail = 0;
    uint32_t count = 0;

    bool EnsureStorage() {
        if (data != nullptr) return true;
        if (capacity == 0) return false;
        data = static_cast<ElementType*>(
            NwxAlocateHeap(static_cast<size_t>(capacity) * sizeof(ElementType)));
        if (data == nullptr) return false;
        for (uint32_t i = 0; i < capacity; ++i) new (&data[i]) ElementType();
        return true;
    }

public:
    // Allocation is lazy so a global ring can be constructed before Nwxinit.
    explicit RingArray(uint32_t maxElements) : capacity(maxElements) {}
    RingArray(const RingArray&) = delete;
    RingArray& operator=(const RingArray&) = delete;

    ~RingArray() {
        if (data == nullptr) return;
        for (uint32_t i = 0; i < capacity; ++i) data[i].~ElementType();
        NwxFreeHeap(data);
        data = nullptr;
    }

    bool Push(const ElementType& item) {
        if (count == capacity || !EnsureStorage()) return false;
        data[head] = item;
        head = (head + 1) % capacity;
        ++count;
        return true;
    }

    bool Push(ElementType&& item) {
        if (count == capacity || !EnsureStorage()) return false;
        data[head] = std::move(item);
        head = (head + 1) % capacity;
        ++count;
        return true;
    }

    bool Pop(ElementType& outItem) {
        if (count == 0 || !EnsureStorage()) return false;
        outItem = std::move(data[tail]);
        data[tail] = ElementType{};
        tail = (tail + 1) % capacity;
        --count;
        return true;
    }

    uint32_t Size() const { return count; }
    uint32_t Capacity() const { return capacity; }
};