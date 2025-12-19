#include "query5.hpp"
#include <iostream>
#include <fstream>
#include <sstream>
#include <thread>
#include <mutex>
#include <unordered_map>
#include <set>
#include <algorithm>
using namespace std;

// Function to parse command line arguments
bool parseArgs(int argc, char *argv[],
               string &r_name,
               std::string &start_date,
               std::string &end_date,
               int &num_threads,
               std::string &table_path,
               std::string &result_path)
{
    for (int i = 1; i < argc; i++)
    {
        std::string arg = argv[i];

        if (arg == "--r_name" && i + 1 < argc)
        {
            r_name = argv[++i];
        }
        else if (arg == "--start_date" && i + 1 < argc)
        {
            start_date = argv[++i];
        }
        else if (arg == "--end_date" && i + 1 < argc)
        {
            end_date = argv[++i];
        }
        else if (arg == "--threads" && i + 1 < argc)
        {
            num_threads = std::stoi(argv[++i]);
        }
        else if (arg == "--table_path" && i + 1 < argc)
        {
            table_path = argv[++i];
        }
        else if (arg == "--result_path" && i + 1 < argc)
        {
            result_path = argv[++i];
        }
    }

    // validation
    if (r_name.empty() || start_date.empty() || end_date.empty() || table_path.empty() || result_path.empty() || num_threads <= 0)
    {
        return false;   
    }

    return true;
}

bool readTable(const std::string &file_path,
               std::vector<std::map<std::string, std::string>> &table,
               const std::vector<std::string> &columns)
{
    std::ifstream file(file_path);
    if (!file.is_open())
    {
        std::cerr << "Failed to open " << file_path << std::endl;
        return false;
    }

    std::string line;
    while (std::getline(file, line))
    {
        std::stringstream ss(line);
        std::string value;
        std::map<std::string, std::string> row;

        for (const auto &col : columns)
        {
            if (!std::getline(ss, value, '|'))
                break;
            row[col] = value;
        }
        table.push_back(row);
    }
    return true;
}

bool readTPCHData(
    const std::string &table_path,
    std::vector<std::map<std::string, std::string>> &customer_data,
    std::vector<std::map<std::string, std::string>> &orders_data,
    std::vector<std::map<std::string, std::string>> &lineitem_data,
    std::vector<std::map<std::string, std::string>> &supplier_data,
    std::vector<std::map<std::string, std::string>> &nation_data,
    std::vector<std::map<std::string, std::string>> &region_data)
{
    return readTable(table_path + "/customer.tbl", customer_data,
                     {"c_custkey", "c_name", "c_address", "c_nationkey"}) &&

           readTable(table_path + "/orders.tbl", orders_data,
                     {"o_orderkey", "o_custkey", "o_orderstatus", "o_totalprice", "o_orderdate"}) &&

           readTable(table_path + "/lineitem.tbl", lineitem_data,
                     {"l_orderkey", "l_partkey", "l_suppkey", "l_linenumber",
                      "l_quantity", "l_extendedprice", "l_discount"}) &&

           readTable(table_path + "/supplier.tbl", supplier_data,
                     {"s_suppkey", "s_name", "s_address", "s_nationkey"}) &&

           readTable(table_path + "/nation.tbl", nation_data,
                     {"n_nationkey", "n_name", "n_regionkey"}) &&

           readTable(table_path + "/region.tbl", region_data,
                     {"r_regionkey", "r_name"});
}

// Function to execute TPCH Query 5 using multithreading
bool executeQuery5(
    const std::string &r_name,
    const std::string &start_date,
    const std::string &end_date,
    int num_threads,
    const std::vector<std::map<std::string, std::string>> &customer_data,
    const std::vector<std::map<std::string, std::string>> &orders_data,
    const std::vector<std::map<std::string, std::string>> &lineitem_data,
    const std::vector<std::map<std::string, std::string>> &supplier_data,
    const std::vector<std::map<std::string, std::string>> &nation_data,
    const std::vector<std::map<std::string, std::string>> &region_data,
    std::map<std::string, double> &results)
{
    // ---------- Region filter ----------
    std::set<std::string> asia_region_keys;
    for (const auto &r : region_data)
    {
        if (r.at("r_name") == r_name)
        {
            asia_region_keys.insert(r.at("r_regionkey"));
        }
    }

    // ---------- Nation maps ----------
    std::unordered_map<std::string, std::string> nationkey_to_name;
    std::set<std::string> asia_nations;

    for (const auto &n : nation_data)
    {
        if (asia_region_keys.count(n.at("n_regionkey")))
        {
            asia_nations.insert(n.at("n_nationkey"));
            nationkey_to_name[n.at("n_nationkey")] = n.at("n_name");
        }
    }

    // ---------- Supplier map ----------
    std::unordered_map<std::string, std::string> supp_to_nation;
    for (const auto &s : supplier_data)
    {
        if (asia_nations.count(s.at("s_nationkey")))
        {
            supp_to_nation[s.at("s_suppkey")] = s.at("s_nationkey");
        }
    }

    // ---------- Customer map ----------
    std::unordered_map<std::string, std::string> cust_to_nation;
    for (const auto &c : customer_data)
    {
        cust_to_nation[c.at("c_custkey")] = c.at("c_nationkey");
    }

    // ---------- Orders filter ----------
    std::unordered_map<std::string, std::string> valid_orders;
    for (const auto &o : orders_data)
    {
        const std::string &date = o.at("o_orderdate");
        if (date >= start_date && date < end_date)
        {
            valid_orders[o.at("o_orderkey")] = o.at("o_custkey");
        }
    }

    // ---------- Lineitem join & revenue ----------
    for (const auto &l : lineitem_data)
    {
        const std::string &orderkey = l.at("l_orderkey");
        if (!valid_orders.count(orderkey))
            continue;

        const std::string &suppkey = l.at("l_suppkey");
        if (!supp_to_nation.count(suppkey))
            continue;

        const std::string &custkey = valid_orders[orderkey];
        const std::string &cust_nation = cust_to_nation[custkey];
        const std::string &supp_nation = supp_to_nation[suppkey];

        if (cust_nation != supp_nation)
            continue;

        const std::string &nation_name = nationkey_to_name[cust_nation];

        double price = std::stod(l.at("l_extendedprice"));
        double discount = std::stod(l.at("l_discount"));
        double revenue = price * (1.0 - discount);

        results[nation_name] += revenue;
    }

    return true;
}

// Function to output results to the specified path
bool outputResults(const std::string &result_path,
                   const std::map<std::string, double> &results)
{
    if (results.empty())
    {
        std::cerr << "No results to output." << std::endl;
        return false;
    }

    // ---- sort by revenue desc ----
    std::vector<std::pair<std::string, double>> sorted_results(
        results.begin(), results.end());

    std::sort(sorted_results.begin(), sorted_results.end(),
              [](const std::pair<std::string, double> &a,
                 const std::pair<std::string, double> &b)
              {
                  return a.second > b.second;
              });

    // ---- console output ----
    std::cout << "\nTPCH Query 5 Result\n";
    for (const auto &r : sorted_results)
    {
        std::cout << r.first << " | " << r.second << std::endl;
    }

    // ---- file output ----
    std::ofstream out(result_path + "/query5_result.txt");
    if (!out.is_open())
    {
        std::cerr << "Failed to write result file." << std::endl;
        return false;
    }

    for (const auto &r : sorted_results)
    {
        out << r.first << "|" << r.second << "\n";
    }

    out.close();

    std::cout << "Result saved to: "
              << result_path << "/query5_result.txt\n";

    return true;
}
