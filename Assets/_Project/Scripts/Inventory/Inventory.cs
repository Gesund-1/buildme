using System.Collections.Generic;
using UnityEngine;

namespace LastShelter
{
    [System.Serializable]
    public class InventoryEntry { public string id; public int quantity; }

    [System.Serializable]
    public class Inventory
    {
        public List<InventoryEntry> items = new List<InventoryEntry>();
        public int Count(string id) { var e = items.Find(x => x.id == id); return e == null ? 0 : e.quantity; }
        public void Add(string id, int amount)
        {
            var e = items.Find(x => x.id == id);
            if (e == null) items.Add(new InventoryEntry { id = id, quantity = amount });
            else e.quantity += amount;
        }
        public bool Remove(string id, int amount)
        {
            var e = items.Find(x => x.id == id);
            if (e == null || e.quantity < amount) return false;
            e.quantity -= amount;
            if (e.quantity <= 0) items.Remove(e);
            return true;
        }
        public string Summary()
        {
            if (items.Count == 0) return "Tas kosong";
            return string.Join("\n", items.ConvertAll(x => x.id + "  x" + x.quantity));
        }
    }
}
