using System.Collections.Generic;
using System.Text;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.UI;

public class Shop : SimulatedIdentity
{
    public Price price = new Price { coins = 5 };
    public Price? offer;
    public Since opened;
    public Clock open;
    public Quiet quiet;
    public Tag tag;
    public Lanes lanes;
    public Grade grade;
    public List<Price> sold = new List<Price>();
    public List<Ware> wares = new List<Ware> { new Ware { left = 2 } };
    public string sign, receipt, best, sure, line, all, shelf, since, lines, marks, safe;
    public Text board;

    [Simulate]
    void Sell()
    {
        if (Match.tick == 1)
            opened.tick = Match.tick;
        sign = $"costs {price}";
        receipt = "paid " + price;
        receipt += price;
        best = $"{offer}" + offer.ToString();
        offer = price;
        sure = $"{offer!} {wares[0]!}" + offer! + offer!.ToString() + tag.ToString();
        line = string.Format("{0} or {1}", price, wares[0]);
        sold.Add(price);
        all = string.Join(", ", sold);
        var text = new StringBuilder();
        text.Append(wares[0]).Append('.');
        shelf = text.ToString() + wares[0].ToString();
        since = "opened " + opened;
        lanes.at[1]++;
        lines = $"{lanes}, " + string.Join(" ", lanes.at);
        grade.points += 20;
        marks = $"{grade}";
        safe = Safe.Said;
        Debug.Log(price);
        open.seconds += Match.deltaTime;
        quiet.noise++;
    }

    // Plain C#, which makes the text of each itself
    [View]
    void Show() => board.text = $"open for {open}, {price}, {quiet}";
}
